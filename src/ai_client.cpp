#include "ai_client.h"
#include <cstring>

namespace {

void copyStr(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  size_t i = 0;
  while (src && src[i] != '\0' && i + 1 < cap) {
    dst[i] = src[i];
    i++;
  }
  dst[i] = '\0';
}

}  // namespace

const char* aiStepName(AiStep s) {
  switch (s) {
    case AI_STEP_STT: return "STT";
    case AI_STEP_LLM: return "LLM";
    case AI_STEP_TTS: return "TTS";
  }
  return "?";
}

const char* aiStepPath(AiStep s) {
  switch (s) {
    case AI_STEP_STT: return "/audio/transcriptions";
    case AI_STEP_LLM: return "/chat/completions";
    case AI_STEP_TTS: return "/audio/speech";
  }
  return "";
}

// ---------------------------------------------------------------------------
// response classification
// ---------------------------------------------------------------------------

AiResult aiClassify(int httpCode) {
  if (httpCode >= 200 && httpCode < 400) return AI_RES_OK;   // 3xx handled upstream
  if (httpCode == 429 || httpCode >= 500) return AI_RES_RETRYABLE;
  if (httpCode == 400 || httpCode == 413) return AI_RES_TEXT_ERROR;   // abort
  if (httpCode == 401 || httpCode == 403) return AI_RES_MISCONFIG;    // bad key
  if (httpCode > 0) return AI_RES_MISCONFIG;   // other 4xx: request-specific, skip
  return AI_RES_TRANSPORT;                     // <=0: offline/timeout/alloc
}

const char* aiResultName(AiResult r) {
  switch (r) {
    case AI_RES_OK:         return "ok";
    case AI_RES_RETRYABLE:  return "retryable";
    case AI_RES_MISCONFIG:  return "misconfig";
    case AI_RES_TEXT_ERROR: return "text-error";
    case AI_RES_TRANSPORT:  return "transport";
  }
  return "?";
}

bool aiResultRetryable(AiResult r) {
  return r == AI_RES_RETRYABLE || r == AI_RES_TRANSPORT;
}

// ---------------------------------------------------------------------------
// endpoint planning + model routing
// ---------------------------------------------------------------------------

bool aiEndpointFor(const ModelEntry& e, AiStep step,
                   const char* overrideBase, const char* overrideKey,
                   AiEndpoint& out) {
  out.base[0] = out.url[0] = out.key[0] = '\0';
  const char* base = (overrideBase && overrideBase[0]) ? overrideBase
                                                       : providerBaseUrl(e.provider);
  if (!base || base[0] == '\0') return false;
  copyStr(out.base, sizeof(out.base), base);
  if (!apiEndpointUrl(base, aiStepPath(step), out.url, sizeof(out.url))) return false;

  const char* key = (overrideKey && overrideKey[0]) ? overrideKey
                                                    : providerApiKey(e.provider);
  copyStr(out.key, sizeof(out.key), key ? key : "");
  return true;
}

const char* aiStepModel(const ModelEntry& e, AiStep s) {
  switch (s) {
    case AI_STEP_STT: return e.stt;
    case AI_STEP_LLM: return e.llm;
    case AI_STEP_TTS: return e.tts;
  }
  return "";
}

const char* aiStepVoice(const ModelEntry& e, AiStep s) {
  return s == AI_STEP_TTS ? e.voice : "";
}

// ---------------------------------------------------------------------------
// request bodies — facades over src/api (the suite proves no duplication)
// ---------------------------------------------------------------------------

bool aiBuildChatBody(const ModelEntry& e, const char* system, const char* user,
                     char* out, size_t cap, size_t& outLen) {
  return apiBuildChat(out, cap, outLen, e.llm, system, user);
}

bool aiBuildTtsBody(const ModelEntry& e, const char* text,
                    char* out, size_t cap, size_t& outLen) {
  return apiBuildTts(out, cap, outLen, e.tts, e.voice, text);
}

bool aiSttLayoutFor(const ModelEntry& e, const char* boundary, uint32_t wavLen,
                    ApiSttLayout& out) {
  return apiSttLayout(boundary, wavLen, e.stt, out);
}

// ---------------------------------------------------------------------------
// failover loop
// ---------------------------------------------------------------------------

int aiNextEligible(const AiCandidate* cand, int n, bool allowPaid, int after) {
  if (!cand || n <= 0) return -1;
  for (int i = after + 1; i < n; i++) {
    if (!cand[i].hasKey || cand[i].inCooldown) continue;
    if (cand[i].paid && !allowPaid) continue;
    return i;
  }
  return -1;
}

void aiNoteFailure(AiCooldowns& c, Provider p, uint32_t nowMs, uint32_t backoffMs) {
  const size_t i = (size_t)p;
  if (i >= sizeof(c.until) / sizeof(c.until[0])) return;
  c.until[i] = nowMs + backoffMs;
}

bool aiInCooldown(const AiCooldowns& c, Provider p, uint32_t nowMs) {
  const size_t i = (size_t)p;
  if (i >= sizeof(c.until) / sizeof(c.until[0])) return false;
  return c.until[i] > nowMs;
}

void aiClearCooldown(AiCooldowns& c, Provider p) {
  const size_t i = (size_t)p;
  if (i < sizeof(c.until) / sizeof(c.until[0])) c.until[i] = 0;
}

// ---------------------------------------------------------------------------
// STT adapter chain (Data/ai-chain.json `stt.chain` — groq -> azure -> gcp)
// ---------------------------------------------------------------------------

const char* aiSttKindName(AiSttKind k) {
  switch (k) {
    case AI_STT_GROQ:  return "groq";
    case AI_STT_AZURE: return "azure";
    case AI_STT_GCP:   return "gcp";
  }
  return "?";
}

int aiNextSttEligible(const AiSttCandidate* cand, int n, bool allowPaid, int after) {
  if (!cand || n <= 0) return -1;
  for (int i = after + 1; i < n; i++) {
    if (!cand[i].hasKey || cand[i].inCooldown) continue;
    if (cand[i].paid && !allowPaid) continue;
    return i;
  }
  return -1;
}

void aiNoteSttFailure(AiSttCooldowns& c, AiSttKind k, uint32_t nowMs, uint32_t backoffMs) {
  const size_t i = (size_t)k;
  if (i >= sizeof(c.until) / sizeof(c.until[0])) return;
  c.until[i] = nowMs + backoffMs;
}

bool aiInSttCooldown(const AiSttCooldowns& c, AiSttKind k, uint32_t nowMs) {
  const size_t i = (size_t)k;
  if (i >= sizeof(c.until) / sizeof(c.until[0])) return false;
  return c.until[i] > nowMs;
}

void aiClearSttCooldown(AiSttCooldowns& c, AiSttKind k) {
  const size_t i = (size_t)k;
  if (i < sizeof(c.until) / sizeof(c.until[0])) c.until[i] = 0;
}

// ---------------------------------------------------------------------------
// TTS provider chain (Azure -> GCP -> Groq)
// ---------------------------------------------------------------------------

const char* aiTtsKindName(AiTtsKind k) {
  switch (k) {
    case AI_TTS_GROQ:  return "groq";
    case AI_TTS_AZURE: return "azure";
    case AI_TTS_GCP:   return "gcp";
  }
  return "?";
}

const char* aiTtsModelFor(AiTtsKind k) {
  switch (k) {
    case AI_TTS_GROQ:  return "canopylabs/orpheus-v1-english";
    case AI_TTS_AZURE: return "emma";
    case AI_TTS_GCP:   return "en-US-Neural2-F";
  }
  return "";
}

const char* aiTtsVoiceFor(AiTtsKind k) {
  switch (k) {
    case AI_TTS_GROQ:  return "troy";
    case AI_TTS_AZURE: return "emma";
    case AI_TTS_GCP:   return "Neural2-F";
  }
  return "";
}

int aiNextTtsEligible(const AiTtsCandidate* cand, int n, bool allowPaid, int after) {
  if (!cand || n <= 0) return -1;
  for (int i = after + 1; i < n; i++) {
    if (!cand[i].hasKey || cand[i].inCooldown) continue;
    if (cand[i].paid && !allowPaid) continue;
    return i;
  }
  return -1;
}

void aiNoteTtsFailure(AiTtsCooldowns& c, AiTtsKind k, uint32_t nowMs, uint32_t backoffMs) {
  const size_t i = (size_t)k;
  if (i >= sizeof(c.until) / sizeof(c.until[0])) return;
  c.until[i] = nowMs + backoffMs;
}

bool aiInTtsCooldown(const AiTtsCooldowns& c, AiTtsKind k, uint32_t nowMs) {
  const size_t i = (size_t)k;
  if (i >= sizeof(c.until) / sizeof(c.until[0])) return false;
  return c.until[i] > nowMs;
}

void aiClearTtsCooldown(AiTtsCooldowns& c, AiTtsKind k) {
  const size_t i = (size_t)k;
  if (i < sizeof(c.until) / sizeof(c.until[0])) c.until[i] = 0;
}

// ---------------------------------------------------------------------------
// paid policy (ROADMAP-voice §5): GROQ/GEMINI free, OPENROUTER per-use paid
// ---------------------------------------------------------------------------

bool aiProviderPaid(Provider p) {
  switch (p) {
    case Provider::GROQ:      return false;
    case Provider::OPENROUTER: return true;   // per-use priced (its `:free` models excepted)
    case Provider::GEMINI:    return false;   // free tier (10 req/day reserve)
  }
  return false;
}

bool aiModelFree(const char* model) {
  if (!model) return false;
  // OpenRouter marks its free tier with a literal ":free" suffix; anything else
  // on a paid provider counts as paid for the allowPaid gate.
  return strstr(model, ":free") != nullptr;
}