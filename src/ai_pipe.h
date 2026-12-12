#pragma once
#include <cstddef>
#include <cstdint>

// S6 AI pipeline (extracted from main.cpp 2026-11-29): STT -> LLM -> TTS against
// an OpenAI-compatible provider (plus the Azure/GCP native STT adapters). Pure
// request building + reply parsing stays in api.h; the transport is net_http.h.
//
// main.cpp owns the live config globals; the worker task snapshots them into an
// AiPipeCfg before each job and runs exactly one pipeline (single job at a time).
// hopName + rtcHope are the live diagnostics main keeps around (g_aiHop / RTC
// crash sentinel) so the panic-after-reboot tooling keeps working.

// ALL the tunable text/audio buffer sizes live in ai_buffers.h — the ONE place
// to configure how long the assistant's answers can be (written + spoken), with
// plain-English comments and compile-time checks. Read it before tuning.
#include "ai_buffers.h"
#include "model_registry.h"   // C1: the pipeline resolves per-step endpoints from the tier entry

#define AI_BASE_LEN   160
#define AI_KEY_LEN    128
#define AI_STT_PATH   "/audio/transcriptions"
#define AI_CHAT_PATH  "/chat/completions"
#define AI_TTS_PATH   "/audio/speech"

struct AiPipeCfg {
  // (v1.39.0) EVERY field has a safe default. main.cpp used to build this as
  // `AiPipeCfg cfg;` (default-init = stack garbage) and never set the v1.36.0
  // ttsProv / apiTtsAzure / apiTtsGcp fields, so the TTS hop strcmp()'d a
  // garbage pointer and PANIC-reset the board after "LLM ok". Host tests used
  // `AiPipeCfg c{}` (zeroed) and never saw it. test_cfg_default_init_is_safe
  // pins this: a forgotten field is now nullptr ("unset"), never garbage.
  const char* apiBase = nullptr;      // OpenAI-compatible default base
  const char* apiStt = nullptr;       // per-step overrides ("" = use apiBase)
  const char* apiChat = nullptr;
  const char* apiTts = nullptr;
  const char* sttProv = nullptr;      // ""/auto = OpenAI multipart | "azure" | "gcp" (forced FIRST in the STT chain)
  const char* sttRegion = nullptr;    // Azure region (used only with the azure STT adapter)
  const char* sttKey = nullptr;       // per-step keys ("" = fall back to aiKey / azure baked)
  const char* chatKey = nullptr;
  const char* ttsKey = nullptr;
  const char* aiKey = nullptr;        // global Bearer key
  // (v1.35.0) TTS provider chain: \"\"/auto = Azure -> GCP -> Groq | \"azure\" |
  // \"gcp\" | \"groq\" (force a single provider). Azure/GCP use their local proxy
  // base URLs (cfg.apiTtsAzure / cfg.apiTtsGcp); Groq uses cfg.apiTts/cfg.apiBase.
  const char* ttsProv = nullptr;
  const char* apiTtsAzure = nullptr;  // Azure TTS proxy base (\"\" = skip Azure in the chain)
  const char* apiTtsGcp = nullptr;    // GCP TTS proxy base (\"\" = skip GCP in the chain)
  const char* sttModel = nullptr;
  const char* chatModel = nullptr;
  const char* ttsModel = nullptr;
  const char* ttsVoice = nullptr;
  const char* sysPrompt = nullptr;    // LLM system prompt
  // (v1.14.0) Orpheus cadence/delivery direction for this job's TTS hop.
  // NULL -> module default (TTS_SPEED_HINT "[fast] "); "" -> no direction;
  // otherwise the provider's documented bracket tag text (e.g. "[fast] ",
  // "[cheerful] "). main owns the live string (g_ttsHint, `ttshint` command,
  // NVS-persisted) and passes it here; the hop still gates on the Orpheus
  // model id so a future non-Orpheus provider never speaks the tag literally.
  const char* ttsHint = nullptr;
  const char* azureKey = nullptr;     // baked Azure fallback key (azure STT and no sttKey)
  // C1 failover wiring (ROADMAP-hardening Track C): the registry tier selected
  // for THIS job (null = default LOW / echo) drives per-step endpoints via
  // aiEndpointFor; allowPaid gates paid fallbacks (ROADMAP-voice §5, default
  // false = never auto-spend).
  const ModelEntry* entry = nullptr;
  bool allowPaid = false;
  // C3 mid-pipeline failover policy (ROADMAP-hardening Track C, STT-TTS-PIPELINE
  // §6/§7) — the THINK budget + the cooldown windows:
  //   budgetMs — wall-clock THINK budget the pipeline enforces ITSELF (main passes
  //     THINK_TIMEOUT_MS = 40 s). Before every hop attempt/failover step, an
  //     elapsed >= budget aborts with -929 ("deadline exceeded") so a retry chain
  //     can never blow past the machine-level THINK ceiling. 0 = guard disabled.
  //   sttCds / llmCds / ttsCds — SESSION-scoped per-provider cooldown windows,
  //     owned by the CALLER (main keeps them across jobs). Null = run-local
  //     (default, host tests). A window is SET on a retryable/transport failure
  //     (10 s backoff) and CLEARED the moment that provider answers OK, so a
  //     provider that 429'd/refused on the last question is skipped by the next
  //     one and recovers without waiting out a stale window.
  uint32_t budgetMs = 0;
  struct AiCooldowns*    llmCds = nullptr;     // full defs in ai_client.h (pointer kept
  struct AiTtsCooldowns* ttsCds = nullptr;     //   opaque here to avoid pulling api.h into
  struct AiSttCooldowns* sttCds = nullptr;     //   every ai_pipe.h consumer)
};

using AiLogFn = void (*)(const char* tag, const char* msg);

// --- pluggable platform + HTTP transport -------------------------------------
// The pipeline is Arduino-free: every hardware/OS dependency is injected so the
// same code runs on the device (src/ai_transport.cpp wires millis/heap_caps/
// esp_random/ngPost* via aiPlatDevice()/aiHttpDevice()) AND in host tests
// (test/test_ai_pipe supplies a fake clock + a mock HTTP responder).

struct AiPlat {
  uint32_t (*nowMs)();              // monotonic ms - millis() on device
  void*    (*alloc)(size_t n);      // PSRAM-capable alloc - heap_caps+fallback on device
  uint32_t (*rand32)();             // entropy for the multipart boundary
  // v1.5.2 diagnostics: heap integrity before the STT body free() - ESP32:
  // heap_caps_check_integrity_all(true) ? 0 : -1; host tests leave it null.
  int      (*heapIntegrity)();
};

struct AiHttp {
  int (*post)(const char* url, const uint8_t* body, uint32_t bodyLen, const char* ctype,
              const char* authKey, uint32_t cap, uint8_t** out, uint32_t& outLen);
  int (*postHdr)(const char* url, const uint8_t* body, uint32_t bodyLen, const char* ctype,
                 const char* hdrName, const char* hdrValue, uint32_t cap,
                 uint8_t** out, uint32_t& outLen);
};

// Run the pipeline. On success returns an HTTP code in [200,400) and hands the
// TTS WAV to *ttsOut (owned by the caller). On failure *ttsOut stays null and a
// negative build/parse code or the failing HTTP code is returned. hopName /
// rtcHope are updated live so the machine + crash sentinel know which hop was
// in flight. `http` must be non-null (callers pass aiHttpDevice() or a mock).
// tierUsed (C2, ROADMAP-hardening Track C): receives the per-question SPOKEN
// tier that actually answered this question - "" = the default/armed tier,
// otherwise the canonical registry name found as the leading word of the STT
// transcript (e.g. "atlas"). Must be non-null; tierCap bounds it.
int aiPipeRun(const AiPipeCfg& cfg,
              volatile const char*& hopName, char* rtcHope,
              AiLogFn log,
              const AiPlat& plat, const AiHttp& http,
              const uint8_t* wav, uint32_t wavLen,
              char* userText, size_t userCap,
              char* replyText, size_t replyCap,
              uint8_t** ttsOut, uint32_t& ttsLen,
              char* tierUsed, size_t tierCap);

// (v1.40.0) TTS-only continuation: speak `textLen` bytes of `text` through the
// same provider chain as the pipeline's TTS hop (cfg supplies the keys/models
// and the tier via cfg.entry). Same return contract as aiPipeRun: [200,400)
// with the WAV in *ttsOut (caller frees), else a negative / HTTP error code.
int aiTtsRun(const AiPipeCfg& cfg,
             volatile const char*& hopName, char* rtcHope,
             AiLogFn log,
             const AiPlat& plat, const AiHttp& http,
             const char* text, size_t textLen,
             uint8_t** ttsOut, uint32_t& ttsLen);
