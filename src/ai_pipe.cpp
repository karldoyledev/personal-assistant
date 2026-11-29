#include "ai_pipe.h"
#include "api.h"
#include "wav.h"
#include <cstddef>
#include <cstring>
#include <cstdio>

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

static const char* sttProviderName(const AiPipeCfg& c) {
  if (c.sttProv && strcmp(c.sttProv, "azure") == 0) return "azure";
  if (c.sttProv && strcmp(c.sttProv, "gcp") == 0)   return "gcp";
  return "openai";
}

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

int aiPipeRun(const AiPipeCfg& cfg,
              volatile const char*& hopName, char* rtcHope,
              AiLogFn log,
              const AiPlat& plat, const AiHttp& http,
              const uint8_t* wav, uint32_t wavLen,
              char* userText, size_t userCap,
              char* replyText, size_t replyCap,
              uint8_t** ttsOut, uint32_t& ttsLen) {
  if (!http.post || !http.postHdr || !plat.nowMs || !plat.alloc)
    return -950;                                  // transport/platform not wired
  char url[AI_BASE_LEN + 48];
  char ctype[96];
  uint8_t* resp = nullptr;          // small STT / LLM JSON reply
  uint32_t respLen = 0;
  int code;
  const uint32_t tStart = plat.nowMs();   // pipeline total
  uint32_t sttMs = 0, llmMs = 0, ttsMs = 0;
  hopName = "";
  if (rtcHope) { rtcHope[0] = '-'; rtcHope[1] = '\0'; }

  // ---- STT: provider dispatch (Groq/OpenAI, Azure, or GCP) ----
  const uint32_t stt0 = plat.nowMs();
  hopName = "STT";
  if (rtcHope) { rtcHope[0]='S'; rtcHope[1]='T'; rtcHope[2]='T'; rtcHope[3]='\0'; }
  const char* sttKey = (cfg.sttKey && cfg.sttKey[0]) ? cfg.sttKey : cfg.aiKey;
  const bool sttAzure = (cfg.sttProv && strcmp(cfg.sttProv, "azure") == 0);
  const bool sttGcp   = (cfg.sttProv && strcmp(cfg.sttProv, "gcp") == 0);
  uint8_t* sttBody = nullptr;
  uint32_t sttBodyLen = 0;
  bool sttBodyOwned = false;            // Azure posts wav in place (never frees)
  char authName_[48];  authName_[0] = '\0';
  char authValue_[AI_KEY_LEN + 32]; authValue_[0] = '\0';
  snprintf(ctype, sizeof(ctype), "application/json");

  if (sttAzure) {
    if (!apiAzureSttUrl(cfg.sttRegion, "en-US", url, sizeof(url))) return -913;
    sttBody = const_cast<uint8_t*>(wav);
    sttBodyLen = wavLen;
    snprintf(ctype, sizeof(ctype), "audio/wav; codecs=\"audio/pcm\"; samplerate=16000");
    const char* azKey = (cfg.sttKey && cfg.sttKey[0]) ? cfg.sttKey : cfg.azureKey;
    if (azKey && azKey[0]) {
      aiStrlcpy(authName_, "Ocp-Apim-Subscription-Key", sizeof(authName_));
      aiStrlcpy(authValue_, azKey, sizeof(authValue_));
    }
  } else if (sttGcp) {
    if (!apiGcpSttUrl(sttKey, url, sizeof(url))) return -913;
    WavInfo wi;
    const uint8_t* pcm = wav; uint32_t n = wavLen;
    if (wavParse(wav, wavLen, wi) && wi.dataOffset + wi.dataSize <= wavLen && wi.dataSize > 0) {
      pcm = wav + wi.dataOffset; n = wi.dataSize;      // raw PCM (no WAV header)
    }
    size_t b64Need = ((size_t)n + 2) / 3 * 4 + 1;
    char* b64 = (char*)plat.alloc(b64Need);
    if (!b64) return -914;
    size_t b64Len = apiBase64Encode(pcm, n, b64, b64Need);
    size_t gcpNeed = b64Len + 200;
    size_t gcpLen = 0;
    char* gcp = (char*)plat.alloc(gcpNeed);
    if (!gcp) { free(b64); return -915; }
    if (!apiBuildGcpStt(gcp, gcpNeed, gcpLen, 16000, "en-US", b64)) {
      free(b64); free(gcp); return -916;
    }
    sttBodyLen = (uint32_t)gcpLen;
    free(b64);
    sttBody = (uint8_t*)gcp; sttBodyOwned = true;
    snprintf(ctype, sizeof(ctype), "application/json");
  } else {
    // OpenAI-compatible multipart: Groq, or whatever `apistt`/`api` points at.
    char boundary[48];
    snprintf(boundary, sizeof(boundary), "----S6%08lX%08lX",
             (unsigned long)plat.rand32(), (unsigned long)plat.rand32());
    ApiSttLayout lay;
    if (!apiSttLayout(boundary, wavLen, cfg.sttModel, lay)) return -911;
    // +1 byte: apiBuildStt() terminates the trailing boundary part with a NUL
    // that lands at offset lay.totalLen. If the buffer were exactly totalLen
    // that NUL is a 1-byte heap overrun that corrupts the NEXT PSRAM block's
    // header; free() then walks a corrupted free-list forever -> whole-board
    // freeze + later PANIC (verified live: "heap integrity before body free:
    // CORRUPT"). This is the STT-hop root cause (only Groq/OpenAI multipart STT
    // exercises this path; Azure STT never built this body).
    uint8_t* mp = (uint8_t*)plat.alloc(lay.totalLen + 1);
    if (!mp) return -912;
    apiBuildStt(mp, lay, boundary, wav, cfg.sttModel);
    snprintf(ctype, sizeof(ctype), "multipart/form-data; boundary=%s", boundary);
    const char* sttBase = (cfg.apiStt && cfg.apiStt[0]) ? cfg.apiStt : cfg.apiBase;
    if (!apiEndpointUrl(sttBase, AI_STT_PATH, url, sizeof(url))) { free(mp); return -913; }
    sttBody = mp; sttBodyLen = lay.totalLen; sttBodyOwned = true;
    if (sttKey && sttKey[0]) {
      aiStrlcpy(authName_, "Authorization", sizeof(authName_));
      snprintf(authValue_, sizeof(authValue_), "Bearer %s", sttKey);
    }
  }
  code = http.postHdr(url, sttBody, sttBodyLen, ctype,
                     (authName_[0] && authValue_[0]) ? authName_ : nullptr,
                     (authName_[0] && authValue_[0]) ? authValue_ : nullptr,
                     AI_JSON_CAP, &resp, respLen);
  sttMs = plat.nowMs() - stt0;

  bool sttOk = false;
  if (code > 0 && code < 400 && resp) {
    if (sttAzure)    sttOk = apiJsonString((const char*)resp, respLen, "DisplayText", userText, userCap);
    else if (sttGcp) sttOk = apiJsonString((const char*)resp, respLen, "transcript", userText, userCap);
    else             sttOk = apiJsonString((const char*)resp, respLen, "text", userText, userCap);
  }
  // v1.5.2 diagnostics: "tls: ended"(net_http) proves http.end() returned.
  // "STT transport returned" proves we got past the transport return + parse.
  // Only if we then also free the big PSRAM body and hang does that free() point.
  if (log) log("AI", "STT transport returned (parse ok)");
  if (sttBodyOwned && sttBody) {
    // v1.5.2 diagnostic: is the PSRAM heap already corrupt before we free the
    // 98 KB multipart body? If yes, a TLS/buffer overrun scribbled on a block
    // header and the free-walk below loops forever (whole-board freeze).
    if (plat.heapIntegrity) {
      char m[64];
      snprintf(m, sizeof(m), "heap integrity before body free: %s",
               plat.heapIntegrity() == 0 ? "OK" : "CORRUPT");
      if (log) log("AI", m);
    }
    free(sttBody);
  }
  if (log) log("AI", "STT body freed (cleanup ok)");
  if (!sttOk) {
    char m[80];
    snprintf(m, sizeof(m), "STT failed (%s): code %d | +%lu ms", sttProviderName(cfg),
             code, (unsigned long)sttMs);
    if (log) log("AI", m);
    char snip[128];
    replySnippet(resp, respLen, snip, sizeof(snip));
    if (snip[0] && log) log("AI", snip);
    if (resp) free(resp);
    return (code > 0 && code < 400) ? -921 : code;
  }
  {
    char m[80];
    snprintf(m, sizeof(m), "STT ok (%s): code %d | +%lu ms | text %u chars",
             sttProviderName(cfg), code, (unsigned long)sttMs,
             (unsigned)strlen(userText));
    if (log) log("AI", m);
  }
  free(resp); resp = nullptr;

  // ---- LLM: chat JSON -> {"choices":[{"message":{"content": ...}}]} ----
  const uint32_t llm0 = plat.nowMs();
  hopName = "LLM";
  if (rtcHope) { rtcHope[0]='L'; rtcHope[1]='L'; rtcHope[2]='M'; rtcHope[3]='\0'; }
  char chat[1024]; size_t chatLen = 0;
  if (!apiBuildChat(chat, sizeof(chat), chatLen, cfg.chatModel, cfg.sysPrompt, userText))
    return -931;
  const char* chatBase = (cfg.apiChat && cfg.apiChat[0]) ? cfg.apiChat : cfg.apiBase;
  if (!apiEndpointUrl(chatBase, AI_CHAT_PATH, url, sizeof(url))) return -932;
  code = http.post(url, (const uint8_t*)chat, (uint32_t)chatLen, "application/json",
                   (cfg.chatKey && cfg.chatKey[0]) ? cfg.chatKey : cfg.aiKey,
                   AI_JSON_CAP, &resp, respLen);
  llmMs = plat.nowMs() - llm0;
  if (code <= 0 || code >= 400 || !resp ||
      !apiJsonString((const char*)resp, respLen, "content", replyText, replyCap)) {
    char m[80];
    snprintf(m, sizeof(m), "LLM failed: code %d | +%lu ms", code, (unsigned long)llmMs);
    if (log) log("AI", m);
    char snip[128];
    replySnippet(resp, respLen, snip, sizeof(snip));
    if (snip[0] && log) log("AI", snip);
    if (resp) free(resp);
    return (code > 0 && code < 400) ? -933 : code;
  }
  {
    char m[80];
    snprintf(m, sizeof(m), "LLM ok: code %d | +%lu ms | reply %u chars",
             code, (unsigned long)llmMs, (unsigned)strlen(replyText));
    if (log) log("AI", m);
  }
  free(resp); resp = nullptr;

  // ---- TTS: JSON -> audio/wav ----
  const uint32_t tts0 = plat.nowMs();
  hopName = "TTS";
  if (rtcHope) { rtcHope[0]='T'; rtcHope[1]='T'; rtcHope[2]='S'; rtcHope[3]='\0'; }
  char tts[1024]; size_t ttsBodyLen = 0;
  if (!apiBuildTts(tts, sizeof(tts), ttsBodyLen, cfg.ttsModel, cfg.ttsVoice, replyText))
    return -941;
  const char* ttsBase = (cfg.apiTts && cfg.apiTts[0]) ? cfg.apiTts : cfg.apiBase;
  if (!apiEndpointUrl(ttsBase, AI_TTS_PATH, url, sizeof(url))) return -942;
  code = http.post(url, (const uint8_t*)tts, (uint32_t)ttsBodyLen, "application/json",
                   (cfg.ttsKey && cfg.ttsKey[0]) ? cfg.ttsKey : cfg.aiKey,
                   512u * 1024u, ttsOut, ttsLen);
  ttsMs = plat.nowMs() - tts0;
  if (code <= 0 || code >= 400 || !*ttsOut || ttsLen <= kWavHeaderSize + 16) {
    char m[80];
    snprintf(m, sizeof(m), "TTS failed: code %d | +%lu ms | %u B",
             code, (unsigned long)ttsMs, (unsigned)(*ttsOut ? ttsLen : 0));
    if (log) log("AI", m);
    if (*ttsOut) { free(*ttsOut); *ttsOut = nullptr; ttsLen = 0; }
    return (code > 0 && code < 400) ? -943 : code;
  }
  {
    char m[96];
    snprintf(m, sizeof(m), "speech ok: %u B wav | +%lu ms",
             (unsigned)ttsLen, (unsigned long)ttsMs);
    if (log) log("AI", m);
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
