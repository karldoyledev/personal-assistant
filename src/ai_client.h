#pragma once
#include "model_registry.h"
#include "api.h"        // api builders/parsers this adapter layers ON TOP of
#include <cstdint>
#include <cstddef>

// Multi-provider AI client (Phase 2 "Models" element — ROADMAP-models.md §5.5).
// All "VM" logic for the voice pipeline that is NOT wire format:
//   - resolves the per-step endpoint (base + path + key) for a registry entry,
//   - routes a step to the registry's model id + voice,
//   - classifies HTTP responses into the ROADMAP-voice failover classes,
//   - picks the next eligible provider in a failover chain (key/cooldown/paid
//     gates) and tracks per-provider cooldown windows.
// Request bodies go through the api builders (apiBuildChat / apiBuildTts /
// apiSttLayout) — this module deliberately never rebuilds them (prod of that
// is the host suite: ai_client output == direct api call output).
// HTTP transport stays in the firmware glue; zero TLS/network code here.

enum AiStep { AI_STEP_STT, AI_STEP_LLM, AI_STEP_TTS };

const char* aiStepName(AiStep s);
const char* aiStepPath(AiStep s);    // "/audio/transcriptions" etc.

// ---- response classification (ROADMAP-voice.md §5 failover classes) ----
enum AiResult {
  AI_RES_OK = 0,        // 2xx/3xx — usable reply
  AI_RES_RETRYABLE,     // 429 / 5xx — cooldown + try next provider
  AI_RES_MISCONFIG,     // 401 / 403 (bad/missing key) — skip this provider
  AI_RES_TEXT_ERROR,    // 400 / 413 — abort, next provider fails identically
  AI_RES_TRANSPORT      // HTTP layer <= 0 (offline/timeout) — treat as retryable
};
AiResult aiClassify(int httpCode);
const char* aiResultName(AiResult r);
bool aiResultRetryable(AiResult r);

#define AI_CLIENT_BASE_LEN 160
#define AI_CLIENT_URL_LEN  208
#define AI_CLIENT_KEY_LEN  128

// A per-step endpoint plan. `key` carries the provider key for the Bearer
// header ("" = send no Authorization header). No wire I/O happens here.
struct AiEndpoint {
  char base[AI_CLIENT_BASE_LEN];
  char url[AI_CLIENT_URL_LEN];
  char key[AI_CLIENT_KEY_LEN];
};

// Resolve the endpoint for one step of a registry entry. overrideBase/Key
// (may be ""/null) let the caller point a step at a different provider — e.g.
// every tier's STT/TTS primary runs on Groq (§5.2) even when the LLM step is
// OpenRouter/Gemini. Without an override the entry's own provider is used.
bool aiEndpointFor(const ModelEntry& e, AiStep step,
                   const char* overrideBase, const char* overrideKey,
                   AiEndpoint& out);

// Model id + voice a step uses for an entry (passthrough to the registry
// fields — the api builders consume these, ai_client never re-queues them).
const char* aiStepModel(const ModelEntry& e, AiStep s);
const char* aiStepVoice(const ModelEntry& e, AiStep s);   // "" unless TTS

// ---- request bodies: thin facades over src/api (no duplicated logic) ----
// LLM JSON  -> apiBuildChat(e.llm, ...)
bool aiBuildChatBody(const ModelEntry& e, const char* system, const char* user,
                     char* out, size_t cap, size_t& outLen);
// TTS JSON  -> apiBuildTts(e.tts, e.voice, ...)
bool aiBuildTtsBody(const ModelEntry& e, const char* text,
                    char* out, size_t cap, size_t& outLen);
// STT multipart layout (the body bytes are written by apiBuildStt in the glue)
bool aiSttLayoutFor(const ModelEntry& e, const char* boundary, uint32_t wavLen,
                    ApiSttLayout& out);

// ---- failover loop (ROADMAP-voice.md §5): priority + eligibility ----
// Per-candidate gates for one position in a chain: provider, has a key, not
// cooling down, and paid-or-free (paid skipped when allowPaid is false).
struct AiCandidate {
  Provider p;
  bool hasKey;
  bool inCooldown;
  bool paid;
};
// Index of the first eligible candidate strictly AFTER `after` (-1 = none).
// Pass after=-1 to start at the chain head.
int aiNextEligible(const AiCandidate* cand, int n, bool allowPaid, int after);

// Per-provider cooldown windows (cached 429/5xx backoff); index = Provider.
struct AiCooldowns { uint32_t until[3]; };
void aiNoteFailure(AiCooldowns& c, Provider p, uint32_t nowMs, uint32_t backoffMs);
bool aiInCooldown(const AiCooldowns& c, Provider p, uint32_t nowMs);
void aiClearCooldown(AiCooldowns& c, Provider p);

// ---- STT adapter chain (Data/ai-chain.json `stt.chain`: groq -> azure -> gcp) ----
// The OpenAI-compatible STT adapter ("groq") AND the two native adapters
// (azure / gcp) are all built into the firmware, so the STT hop can fail over
// across all three. They get a separate kind enum because azure/gcp are NOT
// OpenAI-shaped and are not members of Provider (which describes the tier's
// LLM provider).
enum AiSttKind { AI_STT_GROQ = 0, AI_STT_AZURE, AI_STT_GCP };
const char* aiSttKindName(AiSttKind k);

struct AiSttCandidate {
  AiSttKind kind;
  bool hasKey;
  bool inCooldown;
  bool paid;
};
// Same "first eligible strictly after `after`" rule as aiNextEligible, but for
// the STT adapter chain. Pass after=-1 to start at the chain head.
int aiNextSttEligible(const AiSttCandidate* cand, int n, bool allowPaid, int after);

struct AiSttCooldowns { uint32_t until[3]; };   // one window per AiSttKind
void aiNoteSttFailure(AiSttCooldowns& c, AiSttKind k, uint32_t nowMs, uint32_t backoffMs);
bool aiInSttCooldown(const AiSttCooldowns& c, AiSttKind k, uint32_t nowMs);
void aiClearSttCooldown(AiSttCooldowns& c, AiSttKind k);   // C3: success resets the window

// ---- TTS provider chain (Azure -> GCP -> Groq) -------------------------------
// Azure Speech TTS and Google Cloud TTS are NOT OpenAI-shaped natively, but the
// local proxies (tools/azure_tts_proxy.py / tools/gcp_tts_proxy.py) expose an
// OpenAI-shaped POST /v1/audio/speech, so all three TTS providers can be tried
// as OpenAI-compatible endpoints. Only the base URL, model id and voice differ
// per provider. Groq's Orpheus needs the ttsHint bracket tag; Azure/GCP do not.
enum AiTtsKind { AI_TTS_GROQ = 0, AI_TTS_AZURE, AI_TTS_GCP };
const char* aiTtsKindName(AiTtsKind k);

// Model id / voice a TTS attempt uses for each provider.
const char* aiTtsModelFor(AiTtsKind k);
const char* aiTtsVoiceFor(AiTtsKind k);

struct AiTtsCandidate {
  AiTtsKind kind;
  bool hasKey;
  bool inCooldown;
  bool paid;
};
int aiNextTtsEligible(const AiTtsCandidate* cand, int n, bool allowPaid, int after);

struct AiTtsCooldowns { uint32_t until[3]; };   // one window per AiTtsKind
void aiNoteTtsFailure(AiTtsCooldowns& c, AiTtsKind k, uint32_t nowMs, uint32_t backoffMs);
bool aiInTtsCooldown(const AiTtsCooldowns& c, AiTtsKind k, uint32_t nowMs);
void aiClearTtsCooldown(AiTtsCooldowns& c, AiTtsKind k);   // C3: success resets the window

// ---- provider-level paid policy (ROADMAP-voice §5, `allowPaid=false`) ----
// GROQ + GEMINI are free tiers. OPENROUTER is "per-use paid" in general — EXCEPT
// its `:free` model rotation (the oracle tier's primary), which aiModelFree()
// identifies. The paid gate (= skip when allowPaid=false) must therefore apply
// to the model, not blindly to the provider.
bool aiProviderPaid(Provider p);
bool aiModelFree(const char* model);   // true when the model id is a ":free" rotation member