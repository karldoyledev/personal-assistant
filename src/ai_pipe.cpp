#include "ai_pipe.h"
#include "tts_chunk.h"
#include "api.h"
#include "wav.h"
#include "wavstats.h"       // v1.12.0: TTS content-anomaly retry (pause-packed render detector)
#include "ai_client.h"    // C1: endpoint planning + failover classification/cooldowns
#include "name_extractor.h"  // C2: leading spoken tier-name extraction from the STT text
#include <cstddef>
#include <cstring>
#include <cstdio>

// C1 failover (ROADMAP-hardening Track C): cached backoff after a RETRYABLE
// provider failure (429 / 5xx / transport) before that provider is tried again.
#define AI_STT_BACKOFF_MS 10000UL
#define AI_LLM_BACKOFF_MS 10000UL
#define AI_TTS_BACKOFF_MS 10000UL

// (v1.13.0) Orpheus cadence direction for the TTS hop. VERIFIED LIVE on
// 2026-12-05: the exact firmware body ("2 plus 2 equals 4.", voice troy, 16 kHz)
// deterministically returns a 5.28 s WAV (two draws byte-identical — matches
// the 2026-12-05 board/PC A/B of 5279.8 ms exactly), while the SAME text with
// the documented "[fast]" vocal direction returns 3.12 s (-41%) with a clean
// digital shape (peak -1.8 dBFS, 0% near-full-scale, ~35% quiet — far under
// the 45% v1.12.0 anomaly threshold, so the content-retry never misfires).
// The tag is Orpheus-specific, so it is prepended ONLY to the spoken copy here
// (never the written reply/transcript) and gated on the Orpheus model id.
// Set to "" to disable.
#define TTS_SPEED_HINT "[fast] "

// C3 mid-pipeline failover policy (ROADMAP-hardening Track C) — decided +
// implemented here, documented in STT-TTS-PIPELINE §6/§7. Every aiClassify
// bucket maps to EXACTLY ONE per-hop action:
//   RETRYABLE / TRANSPORT  (429, 5xx, HTTP <=0 — incl. the Groq `HTTP -1`
//     connection-refusal) -> FAILOVER: cool the provider down (10 s) and try
//     the next eligible candidate in that hop's chain (STT: groq->azure->gcp).
//     Each candidate is tried at most ONCE per hop — a blind same-provider
//     retry burns the THINK budget with no new information (§5.9 rows 1/3).
//     An exhausted chain fails CLEANLY with the raw code + class.
//   MISCONFIG  (401 / 403 / other 4xx) -> ABORT on first failure: bad key or
//     request-specific, the next provider fails identically; NO cooldown, the
//     caller surfaces "check key".
//   TEXT_ERROR (400 / 413)               -> ABORT on first failure, same reason.
//   OK         (2xx / 3xx)               -> proceed AND CLEAR that provider's
//     cooldown window — a success means the window is stale, the provider
//     recovered (cooldown RESET timing).
// The cooldown windows are SESSION-scoped (cfg.sttCds/llmCds/ttsCds, owned by
// main across jobs), and the THINK budget (cfg.budgetMs = THINK_TIMEOUT_MS 40 s
// on device) is enforced HERE — not just by the state machine — via the -929
// guard below, so no failover chain can ever burn past the machine deadline.
#define AI_BUDGET_EXCEEDED (-929)   // "deadline exceeded" (machine backstop beat us internally)

// S6 STT -> LLM -> TTS pipeline (extracted from main.cpp 2026-11-29, logging
// reviewed). Arduino-free: the platform (clock/alloc/entropy) and the HTTP
// transport are injected via AiPlat/AiHttp, so this exact code runs on the
// device (ai_transport.cpp) and in host tests (test/test_ai_pipe) against a
// mock clock + mock HTTP responder.
//
// LOGGING CONTRACT (identical across the three hops so failures read the same):
//   - each hop logs `<HOP> ok|failed: code N | +<hopMs> ms | body X B`
//   - hop timings are HOP-LOCAL, NOT cumulative from the pipeline start, so
//     per-hop latency is real (the old single-file version reused one tStart,
//     so "LLM ok in N ms" included the STT time)
//   - a sanitized server-body snippet is printed on every >=400 failure
//   - the final line reports the pipeline total + per-hop breakdown

// Human hop label for the STT adapters (kept "openai" for the OpenAI-multipart
// path so existing logs/tests read identically).
static const char* sttHopName(AiSttKind k) {
  switch (k) {
    case AI_STT_AZURE: return "azure";
    case AI_STT_GCP:   return "gcp";
    default:           return "openai";   // AI_STT_GROQ = OpenAI-compatible multipart
  }
}

// Outcome of ONE STT attempt against one adapter in the chain.
struct SttResult {
  int  code;    // HTTP status or negative transport/build code
  bool ok;      // true = 2xx AND the transcript parsed
};

// Short sanitized snippet of a reply body (control chars -> '.').
static void replySnippet(const uint8_t* resp, uint32_t respLen,
                         char* out, size_t cap) {
  out[0] = '\0';
  if (!resp || cap == 0) return;
  size_t show = respLen < cap - 1 ? (size_t)respLen : cap - 1;
  memcpy(out, resp, show);
  out[show] = '\0';
  for (size_t i = 0; i < show; i++)
    if ((unsigned char)out[i] < 0x20 && out[i] != '\n' && out[i] != '\r' && out[i] != '\t')
      out[i] = '.';
}

// Portable strlcpy (device Arduino has one; host MinGW may not).
static void aiStrlcpy(char* dst, const char* src, size_t cap) {
  if (!dst || cap == 0) return;
  if (!src) { dst[0] = '\0'; return; }
  size_t i = 0;
  while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
  dst[i] = '\0';
}

// C3: the pipeline's OWN wall-clock THINK-budget guard. main passes
// THINK_TIMEOUT_MS (40 s) so a failover chain can never run past the
// machine-level deadline; host tests use tiny budgets to prove the guard trips
// deterministically. budgetMs == 0 disables the guard (legacy callers).
static bool pipeBudgetOk(const AiPipeCfg& cfg, const AiPlat& plat, uint32_t tStart) {
  if (cfg.budgetMs == 0) return true;
  return plat.nowMs() - tStart < cfg.budgetMs;
}

static int pipeBudgetTripped(const char* hop, AiLogFn log) {
  char m[96];
  snprintf(m, sizeof(m),
           "failover: budget guard - deadline reached in %s hop - aborting", hop);
  if (log) log("AI", m);
  return AI_BUDGET_EXCEEDED;
}

// Run a single STT attempt for `kind` (blocking, bounded by the transport's
// per-hop timeout) and parse the transcript into userText. Owns every buffer it
// allocates (frees on every exit) so the caller can simply retry on failure.
// *msOut receives the HOP-LOCAL time of this attempt.
static SttResult sttAttempt(const AiPipeCfg& cfg, const AiPlat& plat, const AiHttp& http,
                            AiSttKind kind, const uint8_t* wav, uint32_t wavLen,
                            char* userText, size_t userCap, AiLogFn log, uint32_t* msOut) {
  const ModelEntry& entry = cfg.entry ? *cfg.entry : modelDefault();
  char url[AI_BASE_LEN + 48];
  char ctype[96];
  snprintf(ctype, sizeof(ctype), "application/json");
  const char* sttKey = (cfg.sttKey && cfg.sttKey[0]) ? cfg.sttKey : cfg.aiKey;
  // Effective STT model: a runtime per-step override wins; otherwise the tier.
  const char* sttModel =
      (cfg.sttModel && cfg.sttModel[0]) ? cfg.sttModel : aiStepModel(entry, AI_STEP_STT);
  uint8_t* resp = nullptr;
  uint32_t respLen = 0;
  uint8_t* sttBody = nullptr;
  uint32_t sttBodyLen = 0;
  bool sttBodyOwned = false;      // Azure posts the WAV in place (never frees)
  char authName_[48];  authName_[0] = '\0';
  char authValue_[AI_KEY_LEN + 32]; authValue_[0] = '\0';
  const uint32_t t0 = plat.nowMs();

  if (kind == AI_STT_AZURE) {
    if (!apiAzureSttUrl(cfg.sttRegion, "en-US", url, sizeof(url))) return { -913, false };
    sttBody = const_cast<uint8_t*>(wav);
    sttBodyLen = wavLen;
    snprintf(ctype, sizeof(ctype), "audio/wav; codecs=\"audio/pcm\"; samplerate=16000");
    const char* azKey = (cfg.sttKey && cfg.sttKey[0]) ? cfg.sttKey : cfg.azureKey;
    if (azKey && azKey[0]) {
      aiStrlcpy(authName_, "Ocp-Apim-Subscription-Key", sizeof(authName_));
      aiStrlcpy(authValue_, azKey, sizeof(authValue_));
    }
  } else if (kind == AI_STT_GCP) {
    if (!apiGcpSttUrl(sttKey, url, sizeof(url))) return { -913, false };
    WavInfo wi;
    const uint8_t* pcm = wav; uint32_t n = wavLen;
    if (wavParse(wav, wavLen, wi) && wi.dataOffset + wi.dataSize <= wavLen && wi.dataSize > 0) {
      pcm = wav + wi.dataOffset; n = wi.dataSize;      // raw PCM (no WAV header)
    }
    size_t b64Need = ((size_t)n + 2) / 3 * 4 + 1;
    char* b64 = (char*)plat.alloc(b64Need);
    if (!b64) return { -914, false };
    size_t b64Len = apiBase64Encode(pcm, n, b64, b64Need);
    size_t gcpNeed = b64Len + 200;
    size_t gcpLen = 0;
    char* gcp = (char*)plat.alloc(gcpNeed);
    if (!gcp) { free(b64); return { -915, false }; }
    if (!apiBuildGcpStt(gcp, gcpNeed, gcpLen, 16000, "en-US", b64)) {
      free(b64); free(gcp); return { -916, false };
    }
    free(b64);
    sttBody = (uint8_t*)gcp; sttBodyLen = (uint32_t)gcpLen; sttBodyOwned = true;
    snprintf(ctype, sizeof(ctype), "application/json");
  } else {
    // OpenAI-compatible multipart: Groq, or whatever `apistt`/`api` points at.
    char boundary[48];
    snprintf(boundary, sizeof(boundary), "----S6%08lX%08lX",
             (unsigned long)plat.rand32(), (unsigned long)plat.rand32());
    ApiSttLayout lay;
    if (!apiSttLayout(boundary, wavLen, sttModel, lay)) return { -911, false };
    // +1 byte is the explicit safety margin for apiBuildStt's trailing NUL at
    // offset totalLen (the v1.5.2 PSRAM heap-corruption lesson, §4.1).
    uint8_t* mp = (uint8_t*)plat.alloc(lay.totalLen + 1);
    if (!mp) return { -912, false };
    apiBuildStt(mp, lay, boundary, wav, sttModel);
    snprintf(ctype, sizeof(ctype), "multipart/form-data; boundary=%s", boundary);
    const char* sttBase = (cfg.apiStt && cfg.apiStt[0]) ? cfg.apiStt : cfg.apiBase;
    AiEndpoint ep;
    if (!aiEndpointFor(entry, AI_STEP_STT, sttBase, sttKey, ep)) { free(mp); return { -913, false }; }
    aiStrlcpy(url, ep.url, sizeof(url));
    sttBody = mp; sttBodyLen = lay.totalLen; sttBodyOwned = true;
    if (sttKey && sttKey[0]) {
      aiStrlcpy(authName_, "Authorization", sizeof(authName_));
      snprintf(authValue_, sizeof(authValue_), "Bearer %s", sttKey);
    }
  }

  int code = http.postHdr(url, sttBody, sttBodyLen, ctype,
                          (authName_[0] && authValue_[0]) ? authName_ : nullptr,
                          (authName_[0] && authValue_[0]) ? authValue_ : nullptr,
                          AI_JSON_CAP, &resp, respLen);
  if (msOut) *msOut = plat.nowMs() - t0;

  bool ok = false;
  if (code > 0 && code < 400 && resp) {
    if (kind == AI_STT_AZURE)    ok = apiJsonString((const char*)resp, respLen, "DisplayText", userText, userCap);
    else if (kind == AI_STT_GCP) ok = apiJsonString((const char*)resp, respLen, "transcript", userText, userCap);
    else                         ok = apiJsonString((const char*)resp, respLen, "text", userText, userCap);
  }
  // v1.5.2 diagnostics: prove we got past the transport return + parse, and
  // check the heap BEFORE freeing the big PSRAM body (a scribble is the freeze).
  if (log) log("AI", "STT transport returned (parse ok)");
  if (sttBodyOwned && sttBody) {
    if (plat.heapIntegrity) {
      char m[64];
      snprintf(m, sizeof(m), "heap integrity before body free: %s",
               plat.heapIntegrity() == 0 ? "OK" : "CORRUPT");
      if (log) log("AI", m);
    }
    free(sttBody);
  }
  if (log) log("AI", "STT body freed (cleanup ok)");
  if (!ok) {
    char m[80];
    snprintf(m, sizeof(m), "STT failed (%s): code %d | +%lu ms", sttHopName(kind),
             code, (unsigned long)(msOut ? *msOut : 0));
    if (log) log("AI", m);
    char snip[128];
    replySnippet(resp, respLen, snip, sizeof(snip));
    if (snip[0] && log) log("AI", snip);
    if (resp) free(resp);
    return { code, false };
  }
  {
    char m[80];
    snprintf(m, sizeof(m), "STT ok (%s): code %d | +%lu ms | text %u chars",
             sttHopName(kind), code, (unsigned long)(msOut ? *msOut : 0),
             (unsigned)strlen(userText));
    if (log) log("AI", m);
  }
  free(resp); resp = nullptr;
  return { code, true };
}


// (v1.40.0) The TTS hop as its own function: aiPipeRun speaks the FIRST chunk
// of the reply with it, and aiTtsRun (main's continuation jobs) speaks each
// following chunk through exactly the same provider chain / checks.
static int ttsHop(const AiPipeCfg& cfg, const ModelEntry& entry,
                  volatile const char*& hopName, char* rtcHope, AiLogFn log,
                  const AiPlat& plat, const AiHttp& http, uint32_t tStart,
                  const char* replyText, size_t textLen,
                  uint8_t** ttsOut, uint32_t& ttsLen, uint32_t& ttsMs) {
  int code = 0;
  // ---- TTS: JSON -> audio/wav ---- (OpenAI-compatible only; azure/gcp TTS
  // adapters are the Voice element. Endpoint is still tier-aware, and a
  // retryable failure is classified + cooled down like the other hops.)
  const uint32_t tts0 = plat.nowMs();
  hopName = "TTS";
  if (rtcHope) { rtcHope[0]='T'; rtcHope[1]='T'; rtcHope[2]='S'; rtcHope[3]='\0'; }
  // C3 THINK-budget guard before this hop does any work (incl. the PSRAM allocs
  // below — no point reserving buffers when the deadline is already spent).
  if (!pipeBudgetOk(cfg, plat, tStart))
    return pipeBudgetTripped("TTS", log);
  // C3: session-scoped TTS cooldown (run-local when the caller passes none).
  AiTtsCooldowns ttsCdsLocal = {};
  AiTtsCooldowns& ttsCds = cfg.ttsCds ? *cfg.ttsCds : ttsCdsLocal;
  const char* ttsKey = (cfg.ttsKey && cfg.ttsKey[0]) ? cfg.ttsKey : cfg.aiKey;
  AiTtsKind ttsOrder[3];
  if (cfg.ttsProv && strcmp(cfg.ttsProv, "azure") == 0) {
    ttsOrder[0] = AI_TTS_AZURE; ttsOrder[1] = AI_TTS_GROQ; ttsOrder[2] = AI_TTS_GCP;
  } else if (cfg.ttsProv && strcmp(cfg.ttsProv, "gcp") == 0) {
    ttsOrder[0] = AI_TTS_GCP; ttsOrder[1] = AI_TTS_GROQ; ttsOrder[2] = AI_TTS_AZURE;
  } else if (cfg.ttsProv && strcmp(cfg.ttsProv, "groq") == 0) {
    ttsOrder[0] = AI_TTS_GROQ; ttsOrder[1] = AI_TTS_AZURE; ttsOrder[2] = AI_TTS_GCP;
  } else {
    ttsOrder[0] = AI_TTS_AZURE; ttsOrder[1] = AI_TTS_GCP; ttsOrder[2] = AI_TTS_GROQ;
  }
  AiTtsCandidate tc[3]; int ntc = 0;
  for (int i = 0; i < 3; i++) {
    const AiTtsKind k = ttsOrder[i];
    bool hasKey = false;
    switch (k) {
      case AI_TTS_GROQ:  hasKey = (ttsKey && ttsKey[0]); break;
      case AI_TTS_AZURE: hasKey = (cfg.apiTtsAzure && cfg.apiTtsAzure[0]); break;
      case AI_TTS_GCP:   hasKey = (cfg.apiTtsGcp && cfg.apiTtsGcp[0]); break;
    }
    tc[ntc++] = { k, hasKey, aiInTtsCooldown(ttsCds, k, plat.nowMs()), false };
  }
  int ttsCode = 0;
  bool ttsOk = false;
  int ttsWonIdx = -1;
  uint8_t* ttsResult = nullptr;
  uint32_t ttsResultLen = 0;
  const AiTtsKind* kPtr = nullptr;
  const char* ttsModel = nullptr;
  const char* ttsVoice = nullptr;
  const char* ttsBase = nullptr;
  const char* ttsK = nullptr;
  AiEndpoint tep = {};
  for (int tried = -1, hop = 0; hop < 6 && !ttsOk; ++hop) {
    if (!pipeBudgetOk(cfg, plat, tStart))
      return pipeBudgetTripped("TTS", log);
    const int idx = aiNextTtsEligible(tc, ntc, cfg.allowPaid, tried);
    if (idx < 0) break;
    tried = idx;
    kPtr = &tc[idx].kind;
    ttsModel = aiTtsModelFor(*kPtr);
    ttsVoice = aiTtsVoiceFor(*kPtr);
    switch (*kPtr) {
      case AI_TTS_GROQ:  ttsBase = (cfg.apiTts && cfg.apiTts[0]) ? cfg.apiTts : cfg.apiBase; break;
      case AI_TTS_AZURE: ttsBase = cfg.apiTtsAzure; break;
      case AI_TTS_GCP:   ttsBase = cfg.apiTtsGcp; break;
    }
    ttsK = (*kPtr == AI_TTS_GROQ) ? ttsKey : nullptr;
    if (!ttsBase || !ttsBase[0] || !aiEndpointFor(entry, AI_STEP_TTS, ttsBase, ttsK, tep)) {
      aiNoteTtsFailure(ttsCds, *kPtr, plat.nowMs(), AI_TTS_BACKOFF_MS);
      continue;
    }
    const char* ttsHint = "";
    if (cfg.ttsModel && strstr(cfg.ttsModel, "orpheus"))
      ttsHint = (cfg.ttsHint != nullptr) ? cfg.ttsHint : TTS_SPEED_HINT;
    size_t hintLen = strlen(ttsHint);
    if (hintLen >= AI_TTS_CHARS) hintLen = 0;   // no room left for the reply: drop the hint
    const size_t replyChars = textLen;   // (v1.40.0) one chunk of the reply
    size_t speakChars = replyChars > AI_TTS_CHARS ? AI_TTS_CHARS : replyChars;
    if (speakChars + hintLen > AI_TTS_CHARS) speakChars = AI_TTS_CHARS - hintLen;
    const size_t speakTotal = speakChars + hintLen;
    char* speak = (char*)plat.alloc(speakTotal + 1);
    if (!speak) { aiNoteTtsFailure(ttsCds, *kPtr, plat.nowMs(), AI_TTS_BACKOFF_MS); continue; }
    if (hintLen) memcpy(speak, ttsHint, hintLen);
    memcpy(speak + hintLen, replyText, speakChars);
    speak[speakTotal] = '\0';
    if (speakChars < replyChars) {
        char m[80];
        snprintf(m, sizeof(m), "speak text clipped to %u chars (reply %u)",
                 (unsigned)speakChars, (unsigned)replyChars);
        if (log) log("AI", m);
    }
    const size_t ttsCap = speakTotal * 2 + 256;
    uint8_t* tts = (uint8_t*)plat.alloc(ttsCap);
    if (!tts) { free(speak); aiNoteTtsFailure(ttsCds, *kPtr, plat.nowMs(), AI_TTS_BACKOFF_MS); continue; }
    size_t ttsBodyLen = 0;
    if (!apiBuildTts((char*)tts, ttsCap, ttsBodyLen, ttsModel, ttsVoice, speak)) {
      free(speak); free(tts); aiNoteTtsFailure(ttsCds, *kPtr, plat.nowMs(), AI_TTS_BACKOFF_MS); continue; }
    free(speak);
    // (v1.39.0) CRASH FIX: these were named ttsOut / ttsLen, shadowing the
    // function's out-params, so `!*ttsOut` dereferenced this LOCAL pointer -
    // NULL whenever a provider's POST failed -> LoadProhibited reset right
    // after "LLM ok" (seen on the board after a BOOT-press question).
    uint8_t* wav = nullptr;
    uint32_t wavLen = 0;
    const uint32_t attempt0 = plat.nowMs();
    code = http.post(tep.url, tts, (uint32_t)ttsBodyLen, "application/json",
                     tep.key[0] ? tep.key : nullptr,
                     AI_TTS_WAV_CAP, &wav, wavLen);
    ttsMs = plat.nowMs() - attempt0;
    bool done = false;
    for (int attempt = 0; attempt < 2 && !done; ++attempt) {
      if (code <= 0 || code >= 400 || !wav || wavLen <= kWavHeaderSize + 16) {
        ttsCode = code;
        char m[80];
        snprintf(m, sizeof(m), "TTS failed: code %d | +%lu ms | %u B",
                 code, (unsigned long)ttsMs, (unsigned)(wav ? wavLen : 0));
        if (log) log("AI", m);
        const AiResult cls = aiClassify(code);
        if (aiResultRetryable(cls)) {
          char m2[96];
          snprintf(m2, sizeof(m2),
                   "failover: TTS %s retryable (%s) - trying next",
                   aiTtsKindName(*kPtr), aiResultName(cls));
          if (log) log("AI", m2);
          aiNoteTtsFailure(ttsCds, *kPtr, plat.nowMs(), AI_TTS_BACKOFF_MS);
        }
        if (wav) { free(wav); wav = nullptr; wavLen = 0; }
        free(tts); tts = nullptr;   // (v1.39.0) was freed again after the loop
        if (aiResultRetryable(cls)) break;   // try next provider
        return (code > 0 && code < 400) ? -943 : code; // misconfig/text-error -> fail
      }
      // Content check: parse + one-pass stats over the reply (pure wavstats).
      bool anomalous = true;
      WavInfo awi;
      if (wavParse(wav, wavLen, awi) && awi.dataSize > 0 &&
          awi.bitsPerSample == 16 &&
          awi.dataOffset + awi.dataSize <= wavLen) {
        WavStats ast;
        wavStats16((const int16_t*)(wav + awi.dataOffset),
                   awi.dataSize / 2, awi.sampleRate, ast);
        anomalous = wavAnomalous(ast, awi.sampleRate, (uint32_t)speakChars);
        if (log) {
          char m[120];
          snprintf(m, sizeof(m),
                   "TTS stats: %lu ms, peak %u, quiet %lu/%lu (%.0f%%)",
                   (unsigned long)ast.ms, (unsigned)ast.peakAbs,
                   (unsigned long)ast.quiet, (unsigned long)ast.n,
                   100.0 * (double)ast.quiet / (double)(ast.n ? ast.n : 1));
          log("AI", m);
        }
      }
      if (!anomalous) { ttsOk = true; ttsWonIdx = idx; break; }
      if (attempt == 1) {
        if (log) log("AI", "TTS content still anomalous - playing anyway (2nd draw)");
        ttsOk = true; ttsWonIdx = idx; break;
      }
      if (!pipeBudgetOk(cfg, plat, tStart)) {
        if (log) log("AI", "TTS content anomaly - THINK budget spent, playing as-is");
        ttsOk = true; ttsWonIdx = idx; break;
      }
      if (log) log("AI", "TTS content anomaly (pause-packed/short render) - retrying once");
      free(wav); wav = nullptr; wavLen = 0;
      code = http.post(tep.url, tts, (uint32_t)ttsBodyLen, "application/json",
                       tep.key[0] ? tep.key : nullptr,
                       AI_TTS_WAV_CAP, &wav, wavLen);
      ttsMs = plat.nowMs() - attempt0;
    }
    free(tts);
    if (ttsOk) {
      ttsResult = wav;
      ttsResultLen = wavLen;
    }
  }
  if (ttsOk) {
    *ttsOut = ttsResult;
    ttsLen = ttsResultLen;
    aiClearTtsCooldown(ttsCds, tc[ttsWonIdx].kind);
    char m[96];
    snprintf(m, sizeof(m), "speech ok: %u B wav | +%lu ms",
             (unsigned)ttsLen, (unsigned long)ttsMs);
    if (log) log("AI", m);
  }
  if (!ttsOk) {
    if (ttsCode == 0) {
      if (log) log("AI", "TTS failed: no eligible provider (keys / cooldown / paid)");
      return -934;
    }
    return (ttsCode > 0 && ttsCode < 400) ? -943 : ttsCode;
  }
  return code;
}

int aiPipeRun(const AiPipeCfg& cfg,
              volatile const char*& hopName, char* rtcHope,
              AiLogFn log,
              const AiPlat& plat, const AiHttp& http,
              const uint8_t* wav, uint32_t wavLen,
              char* userText, size_t userCap,
              char* replyText, size_t replyCap,
              uint8_t** ttsOut, uint32_t& ttsLen,
              char* tierUsed, size_t tierCap) {
  if (!http.post || !http.postHdr || !plat.nowMs || !plat.alloc)
    return -950;                                  // transport/platform not wired
  uint8_t* resp = nullptr;          // small STT / LLM JSON reply
  uint32_t respLen = 0;
  int code;
  // Mutable local copy: the STT hop always uses cfg.entry (the tier armed for
  // THIS job), but C2 may re-route the LLM/TTS hops to a SPOKEN tier below.
  ModelEntry entry = cfg.entry ? *cfg.entry : modelDefault();
  const uint32_t tStart = plat.nowMs();   // pipeline total
  uint32_t sttMs = 0, llmMs = 0, ttsMs = 0;
  hopName = "";
  if (rtcHope) { rtcHope[0] = '-'; rtcHope[1] = '\0'; }

  // ---- STT hop: failover chain groq -> azure -> gcp (Data/ai-chain.json) ----
  // All three adapters are fully built in this firmware. On a RETRYABLE failure
  // (429 / 5xx / transport — incl. the Groq `HTTP -1` connection refusal seen on
  // a healthy WAN, 2026-11-29) the next eligible adapter is tried and the failed
  // one gets a cooldown; 401/403 (bad key) and 400/413 (abort) do NOT fail over
  // — the next provider would fail identically.
  const uint32_t stt0 = plat.nowMs();
  hopName = "STT";
  if (rtcHope) { rtcHope[0]='S'; rtcHope[1]='T'; rtcHope[2]='T'; rtcHope[3]='\0'; }
  const char* sttKey = (cfg.sttKey && cfg.sttKey[0]) ? cfg.sttKey : cfg.aiKey;
  // C3: cooldown windows are SESSION-scoped when the caller hands them in
  // (main), else run-local so host tests/legacy callers are unchanged.
  AiSttCooldowns sttCdsLocal = {};
  AiSttCooldowns& sttCds = cfg.sttCds ? *cfg.sttCds : sttCdsLocal;
  // Priority: an explicit `sttprov azure|gcp` forces that adapter FIRST;
  // otherwise the canonical chain order (groq -> azure -> gcp).
  AiSttKind order[3];
  if (cfg.sttProv && strcmp(cfg.sttProv, "gcp") == 0) {
    order[0] = AI_STT_GCP; order[1] = AI_STT_AZURE; order[2] = AI_STT_GROQ;
  } else if (cfg.sttProv && strcmp(cfg.sttProv, "azure") == 0) {
    order[0] = AI_STT_AZURE; order[1] = AI_STT_GROQ; order[2] = AI_STT_GCP;
  } else {
    order[0] = AI_STT_GROQ; order[1] = AI_STT_AZURE; order[2] = AI_STT_GCP;
  }
  AiSttCandidate sc[3]; int nsc = 0;
  for (int i = 0; i < 3; i++) {
    const AiSttKind k = order[i];
    bool hasKey = false;
    switch (k) {
      case AI_STT_GROQ:  hasKey = (sttKey && sttKey[0]); break;   // Bearer key
      case AI_STT_AZURE: hasKey = ((cfg.sttKey && cfg.sttKey[0]) ||
                                   (cfg.azureKey && cfg.azureKey[0])); break;
      default:           hasKey = (sttKey && sttKey[0]); break;  // gcp key rides the query string
    }
    sc[nsc++] = { k, hasKey, aiInSttCooldown(sttCds, k, stt0), /*paid*/ false };
  }
  int sttCode = 0;
  bool sttOk = false;
  int sttWonIdx = -1;           // C3: the adapter that ANSWERED (cooldown clear target)
  for (int tried = -1, hop = 0; hop < 6; ++hop) {   // bounded; chain <= 3
    // C3 THINK-budget guard: refuse to try another candidate once the
    // pipeline's wall-clock budget (THINK_TIMEOUT_MS on device) is spent.
    if (!pipeBudgetOk(cfg, plat, tStart))
      return pipeBudgetTripped("STT", log);
    const int idx = aiNextSttEligible(sc, nsc, cfg.allowPaid, tried);
    if (idx < 0) break;
    tried = idx;
    uint32_t ms = 0;
    const SttResult r = sttAttempt(cfg, plat, http, sc[idx].kind, wav, wavLen,
                                   userText, userCap, log, &ms);
    sttCode = r.code; sttMs = ms; sttOk = r.ok;
    if (sttOk) { sttWonIdx = idx; break; }
    const AiResult cls = aiClassify(r.code);
    if (aiResultRetryable(cls)) {
      char m[96];
      snprintf(m, sizeof(m), "failover: STT %s failed (%s) - cooldown, trying next",
               aiSttKindName(sc[idx].kind), aiResultName(cls));
      if (log) log("AI", m);
      aiNoteSttFailure(sttCds, sc[idx].kind, plat.nowMs(), AI_STT_BACKOFF_MS);
      continue;
    }
    break;    // misconfig / text-error: next provider fails identically (no failover)
  }
  // C3 cooldown RESET timing: a success means that adapter recovered — clear its
  // window NOW so it re-enters the chain immediately (no stale backoff).
  if (sttOk && sttWonIdx >= 0)
    aiClearSttCooldown(sttCds, sc[sttWonIdx].kind);
  if (!sttOk) {
    if (sttCode == 0) {
      if (log) log("AI", "STT failed: no eligible provider (keys / cooldown / paid)");
      return -934;
    }
    // sttAttempt already logged "STT failed (...)": return the raw HTTP/transport
    // code (-921 still means "HTTP 200 but no transcript text").
    code = sttCode;
    return (code > 0 && code < 400) ? -921 : code;
  }
  code = sttCode;
  // ---- C2 (ROADMAP-hardening Track C): per-question spoken-name routing ----
  // The STT transcript may lead with a registry name ("atlas, what is ...?").
  // name_extractor (pure + host-tested, src/name_extractor.cpp) checks the
  // leading word; when it names a tier, THIS question is routed to that tier
  // before the LLM hop — the same effective config `model <name>` would have
  // applied, but one-shot (the persisted default / per-step globals are
  // untouched). The name is stripped so the LLM sees only the question;
  // anonymous stays on the armed default entry (cfg.entry "" -> LOW / echo).
  // A transcript that is ONLY a tier name has no question to route and keeps
  // its full text (degenerate guard).
  char spoke[16];
  char stripBuf[AI_TEXT_LEN];
  const bool routed = extractName(userText, spoke, sizeof(spoke),
                                  stripBuf, sizeof(stripBuf)) && stripBuf[0] != '\0';
  if (tierUsed && tierCap) {
    if (routed) aiStrlcpy(tierUsed, spoke, tierCap);
    else        tierUsed[0] = '\0';
  }
  if (routed) {
    entry = modelByName(spoke);          // tier drives LLM + TTS for this question
    aiStrlcpy(userText, stripBuf, userCap); // deliver the question, not the leading name
    char m[88];
    snprintf(m, sizeof(m), "tier: spoke \"%s\" -> %s [%s / %s]",
             spoke, entry.name, tierName(entry.tier), providerName(entry.provider));
    if (log) log("AI", m);
  }



  // ---- LLM: chat JSON with failover over the tier's provider chain ----
  // Each tier's model id lives on ONE provider today (LOW/MEDIUM = groq,
  // HARD = openrouter `:free`), so the LLM chain is provider-single and the
  // loop classifies the response: a retryable result cools the provider down
  // and fails CLEANLY (raw 429/5xx/-1, never a fabricated -9xx "AI error").
  // The :free model rotation + paid backup is ROADMAP-hardening C3.
  const uint32_t llm0 = plat.nowMs();
  hopName = "LLM";
  if (rtcHope) { rtcHope[0]='L'; rtcHope[1]='L'; rtcHope[2]='M'; rtcHope[3]='\0'; }
  // C2: a SPOKEN tier routes this question's LLM step to the tier's own model +
  // provider base (`model <name>` semantics); without one, the runtime per-step
  // override wins (C1 semantics: cfg.chatModel / cfg.apiChat first).
  const char* chatModel =
      routed ? aiStepModel(entry, AI_STEP_LLM)
             : ((cfg.chatModel && cfg.chatModel[0]) ? cfg.chatModel
                                                    : aiStepModel(entry, AI_STEP_LLM));
  const char* chatBase =
      (cfg.apiChat && cfg.apiChat[0]) ? cfg.apiChat
      : (routed ? providerBaseUrl(entry.provider) : cfg.apiBase);
  const char* chatKey = (cfg.chatKey && cfg.chatKey[0]) ? cfg.chatKey : cfg.aiKey;
  if (!chatBase || chatBase[0] == '\0' || !chatKey || chatKey[0] == '\0') {
    if (log) log("AI", "LLM failed: no chat base or key configured");
    return -932;
  }
  char chat[1024]; size_t chatLen = 0;
  if (!apiBuildChat(chat, sizeof(chat), chatLen, chatModel, cfg.sysPrompt, userText))
    return -931;
  // C3: session-scoped LLM cooldown (run-local when the caller passes none).
  AiCooldowns llmCdsLocal = {};
  AiCooldowns& llmCds = cfg.llmCds ? *cfg.llmCds : llmCdsLocal;
  const Provider llmProv = entry.provider;
  // allowPaid gate at the MODEL level: a `:free` OpenRouter model (the oracle
  // tier's primary) is free and stays eligible; the C3 paid backup is gated.
  const bool llmPaid = aiProviderPaid(llmProv) && !aiModelFree(chatModel);
  AiCandidate lc[1] = { { llmProv, /*hasKey*/ true, aiInCooldown(llmCds, llmProv, llm0), llmPaid } };
  if (aiNextEligible(lc, 1, cfg.allowPaid, -1) < 0) {
    if (log) log("AI", "LLM failed: no eligible provider for this tier (paid model under allowPaid=false)");
    return -934;
  }
  bool llmTrunc = false;
  AiEndpoint ep;
  if (!aiEndpointFor(entry, AI_STEP_LLM, chatBase, chatKey, ep)) return -932;
  // C3 THINK-budget guard before the hop's first attempt (LLM today has a single
  // candidate — the tier's provider — so this is also the only per-hop gate).
  if (!pipeBudgetOk(cfg, plat, tStart))
    return pipeBudgetTripped("LLM", log);
  code = http.post(ep.url, (const uint8_t*)chat, (uint32_t)chatLen, "application/json",
                   ep.key[0] ? ep.key : nullptr,
                   AI_JSON_CAP, &resp, respLen);
  llmMs = plat.nowMs() - llm0;
  const bool llmParsed = (code > 0 && code < 400 && resp &&
                          apiJsonStringSoft((const char*)resp, respLen, "content",
                                            replyText, replyCap, &llmTrunc));
  if (!llmParsed) {
    char m[80];
    snprintf(m, sizeof(m), "LLM failed: code %d | +%lu ms | class %s", code,
             (unsigned long)llmMs, aiResultName(aiClassify(code)));
    if (log) log("AI", m);
    char snip[128];
    replySnippet(resp, respLen, snip, sizeof(snip));
    if (snip[0] && log) log("AI", snip);
    if (resp) free(resp);
    resp = nullptr;
    const AiResult cls = aiClassify(code);
    if (aiResultRetryable(cls)) {
      char m2[96];
      snprintf(m2, sizeof(m2), "failover: LLM %s retryable (%s) - no free fallback provider",
               providerName(llmProv), aiResultName(cls));
      if (log) log("AI", m2);
      aiNoteFailure(llmCds, llmProv, plat.nowMs(), AI_LLM_BACKOFF_MS);
      return code;      // raw 429/5xx/-1 surfaced as-is (never a fabricated -9xx)
    }
    return (code > 0 && code < 400) ? -933 : code;
  }
  if (llmTrunc) {
    // A long answer is CLIPPED, never a failure (the old -933-from-112-byte
    // extract bug is fixed).
    char m[72];
    snprintf(m, sizeof(m), "LLM reply clipped to %u chars (cap %u)",
             (unsigned)strlen(replyText), (unsigned)replyCap);
    if (log) log("AI", m);
  }
  // C3 cooldown RESET timing: success = the LLM provider recovered -> clear.
  aiClearCooldown(llmCds, llmProv);
  {
    char m[80];
    snprintf(m, sizeof(m), "LLM ok: code %d | +%lu ms | reply %u chars",
             code, (unsigned long)llmMs, (unsigned)strlen(replyText));
    if (log) log("AI", m);
  }
  free(resp); resp = nullptr;

  // (v1.40.0) Speak only the FIRST chunk here (Groq Orpheus takes <= 200
  // chars per request and drops the end of longer input). main speaks the
  // rest with aiTtsRun while this chunk plays.
  {
    const size_t firstLen = ttsChunkLen(replyText, AI_TTS_CHUNK);
    const size_t replyLenNow = strlen(replyText);
    if (firstLen < replyLenNow) {
      char m[96];
      snprintf(m, sizeof(m), "speaking in parts: first %u of %u chars",
               (unsigned)firstLen, (unsigned)replyLenNow);
      if (log) log("AI", m);
    }
    const int tcode = ttsHop(cfg, entry, hopName, rtcHope, log, plat, http, tStart,
                             replyText, firstLen, ttsOut, ttsLen, ttsMs);
    if (!(tcode >= 200 && tcode < 400)) return tcode;
    code = tcode;
  }
  {
    char m[96];
    snprintf(m, sizeof(m), "pipeline ok in %lu ms (stt +%lu, llm +%lu, tts +%lu)",
             (unsigned long)(plat.nowMs() - tStart),
             (unsigned long)sttMs, (unsigned long)llmMs, (unsigned long)ttsMs);
    if (log) log("AI", m);
  }
  return code;
}

// (v1.40.0) Speak one more chunk of an already-answered reply (no STT/LLM).
int aiTtsRun(const AiPipeCfg& cfg,
             volatile const char*& hopName, char* rtcHope,
             AiLogFn log,
             const AiPlat& plat, const AiHttp& http,
             const char* text, size_t textLen,
             uint8_t** ttsOut, uint32_t& ttsLen) {
  if (!http.post || !http.postHdr || !plat.nowMs || !plat.alloc)
    return -950;
  if (!ttsOut) return -950;
  *ttsOut = nullptr; ttsLen = 0;
  if (!text || textLen == 0) return -943;
  const ModelEntry entry = cfg.entry ? *cfg.entry : modelDefault();
  uint32_t ms = 0;
  hopName = "";
  if (rtcHope) { rtcHope[0] = '-'; rtcHope[1] = ' '; }
  return ttsHop(cfg, entry, hopName, rtcHope, log, plat, http, plat.nowMs(),
                text, textLen, ttsOut, ttsLen, ms);
}
