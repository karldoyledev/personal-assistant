// Host unit tests for src/ai_pipe.cpp (Unity, `pio test -e native`) using a
// MOCK clock + MOCK HTTP responder. This exercises the REAL pipeline code
// (body building, provider dispatch, JSON parsing, hop timing, WAV-length
// guard and the hop logging) with NO hardware and NO network.
//
// Builds exactly like the other host suites: the test .cpp #includes the pure
// module sources directly (api.cpp / wav.cpp / ai_pipe.cpp).
#include <unity.h>
#include "../canary.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <algorithm>
#include <string>
#include <vector>
#include "../../src/api.cpp"
#include "../../src/wav.cpp"
#include "../../src/wavstats.cpp"
#include "../../src/model_registry.cpp"
#include "../../src/name_extractor.cpp"
#include "../../src/ai_client.cpp"
#include "../../src/tts_chunk.cpp"
#include "../../src/ai_pipe.cpp"

// ===========================================================================
// mock platform (fake clock advances per call so hop timings are > 0)
// ===========================================================================

static uint32_t gNow = 100000;
static uint32_t mockNowMs() { gNow += 7; return gNow; }
static void*    mockAlloc(size_t n) { return malloc(n ? n : 1); }
static uint32_t mockRand() { static uint32_t r = 0x1234u; return (r = r * 1103515245u + 12345u); }

// ===========================================================================
// mock HTTP responder: canned bodies per endpoint + scriptable failure modes
// ===========================================================================

enum MockMode {
  M_OK,          // every hop 200 + well-formed
  M_STT_401,     // STT 401 {"error":"Unauthorized"}
  M_STT_EMPTY,   // STT 200 {} (no "text"/DisplayText/transcript key)
  M_STT_NAME_ATLAS,  // C2: STT text leads with the atlas tier name
  M_STT_NAME_ORACLE, // C2: STT text leads with the oracle tier name
  M_STT_OVERFLOW,// STT 200 with a transcript LONGER than AI_TEXT_LEN (limit: -921)
  M_LLM_429,     // LLM 429 {"error":"rate limited"}
  M_LLM_LONG,    // LLM 200 with a 10000-char content (clipped to AI_REPLY_LEN)
  M_LLM_EXACT,   // LLM 200 content == AI_REPLY_LEN-1 (exact fit, NOT clipped)
  M_LLM_BODY_TRUNC, // LLM 200 body cut mid-string (transport cap: real failure -933)
  M_TTS_SHORT,   // TTS 200 with a body below the minimum playable length
  M_TTS_JUST_SMALL, // TTS 200 with exactly kWavHeaderSize+16 bytes (reject boundary)
  M_TTS_JUST_BIG,   // TTS 200 with exactly kWavHeaderSize+17 bytes (accept boundary)
  M_TTS_MAX,     // TTS 200 with a WAV filling AI_TTS_WAV_CAP exactly (2 MB)
  // v1.12.0 content-anomaly retry modes: the FIRST TTS draw is a pause-packed
  // (>45% dead air) render — the real Groq Orpheus 2x anomaly of 2026-12-05 —
  // and the SECOND draw is either normal (retry succeeds) or still bad (the
  // pipeline must play the second draw rather than fail the whole job).
  M_TTS_ANOMALY_THEN_OK,   // draw 1 = pause-packed, draw 2+ = normal
  M_TTS_ANOMALY_ALWAYS,    // every draw = pause-packed
  // v1.39.0 crash regressions: a TTS POST that fails leaves the body NULL.
  M_TTS_TRANSPORT,         // TTS -> -1, body NULL (was a NULL deref -> board reset)
  M_TTS_429,               // TTS -> 429, body NULL (was a double free of the request body)
  // C1 failover trigger modes: the PRIMARY STT adapter fails retryable and the
  // fallback adapters answer normally (or all fail) — proves the wiring drives
  // aiClassify + aiNextSttEligible from device code.
  M_STT_GROQ_429,      // OpenAI-multipart STT -> 429 ; azure/gcp -> 200
  M_STT_TRANSPORT,     // OpenAI-multipart STT -> -1 (HTTP -1) ; azure/gcp -> 200
  M_STT_TRANSPORT_ALL, // every STT adapter -> -1 (whole chain refuses)
  M_LLM_TRANSPORT,     // LLM -> -1 (transport refusal, the live Groq case)
};
static MockMode gMode = M_OK;
struct Call { std::string url; size_t bodyLen; std::string body; };  // body echoed for asserts (C2)
static std::vector<Call> gCalls;

static uint8_t* clone(const char* s, uint32_t* lenOut) {
  const size_t n = strlen(s) + 1;              // include NUL so parsers are happy
  uint8_t* p = (uint8_t*)malloc(n);
  memcpy(p, s, n);
  *lenOut = (uint32_t)n;
  return p;
}

static int mockRequest(const char* url, const uint8_t* body, uint32_t bodyLen, uint32_t cap,
                       uint8_t** out, uint32_t& outLen) {
  *out = nullptr; outLen = 0;
  std::string reqBody;                                 // C2: echo the request body so tests can assert it
  if (body && bodyLen) {
    const size_t bn = bodyLen < 2048 ? (size_t)bodyLen : 2048;
    reqBody.assign((const char*)body, bn);
  }
  gCalls.push_back({ std::string(url ? url : ""), (size_t)bodyLen, reqBody });
  const bool isOpenAiStt = url && strstr(url, "/audio/transcriptions") != nullptr;
  const bool isAzureStt  = url && strstr(url, ".stt.speech.microsoft.com") != nullptr;
  const bool isGcpStt    = url && strstr(url, "speech.googleapis.com") != nullptr;
  const bool isLlm       = url && strstr(url, "/chat/completions") != nullptr;
  const bool isTts       = url && strstr(url, "/audio/speech") != nullptr;
  uint32_t n = 0;

  if (isAzureStt || isGcpStt || isOpenAiStt) {
    switch (gMode) {
      case M_STT_401:   *out = clone("{\"error\":\"Unauthorized\"}", &n); outLen = n; return 401;
      case M_STT_EMPTY: *out = clone("{}", &n);                           outLen = n; return 200;
      case M_STT_NAME_ATLAS:  // C2: a leading tier name in the transcript
        *out = clone("{\"text\":\"atlas, what is the capital of france?\"}", &n); outLen = n; return 200;
      case M_STT_NAME_ORACLE: // C2: routes to the HARD / OpenRouter :free tier
        *out = clone("{\"text\":\"oracle, explain gravity in one sentence\"}", &n); outLen = n; return 200;
      case M_STT_OVERFLOW: {
        // Transcript LONGER than the 112-char STT buffer: the input side is
        // strict on purpose (never silently truncate the USER's own question),
        // so the pipeline must refuse with -921, not deliver a cut question to
        // the LLM. (B4 limit test.)
        std::string s = "{\"text\":\"";
        for (int i = 0; i < 500; i++) s += (char)('a' + (i % 26));
        s += "\"}";
        *out = clone(s.c_str(), &n); outLen = n; return 200;
      }
      case M_STT_GROQ_429:
        if (isOpenAiStt) { *out = clone("{\"error\":\"rate limited\"}", &n); outLen = n; return 429; }
        // azure/gcp answer normally here: the whole point is the hop FAILS OVER.
        *out = clone(isAzureStt ? "{\"DisplayText\":\"bonjour tout le monde\"}"
                                : "{\"transcript\":\"hello from gcp\"}", &n);
        outLen = n; return 200;
      case M_STT_TRANSPORT:
        if (isOpenAiStt) return -1;      // the live Groq HTTP -1 connection refusal
        *out = clone(isAzureStt ? "{\"DisplayText\":\"bonjour tout le monde\"}"
                                : "{\"transcript\":\"hello from gcp\"}", &n);
        outLen = n; return 200;
      case M_STT_TRANSPORT_ALL:
        return -1;                       // whole chain refuses: raw code must survive
      default: {
        if (isAzureStt) *out = clone("{\"DisplayText\":\"bonjour tout le monde\"}", &n);
        else if (isGcpStt) *out = clone("{\"transcript\":\"hello from gcp\"}", &n);
        else            *out = clone("{\"text\":\"the capital of france is paris\"}", &n);
        outLen = n;
        return 200;
      }
    }
  }
  if (isLlm) {
    if (gMode == M_LLM_TRANSPORT) return -1;   // C1: the live Groq HTTP -1 refusal
    if (gMode == M_LLM_429) { *out = clone("{\"error\":\"rate limited\"}", &n); outLen = n; return 429; }
    if (gMode == M_LLM_LONG) {
      // A 10000-char answer: far past AI_REPLY_LEN (8192) + the TTS speak clip
      // (AI_TTS_CHARS). Exercises BOTH truncation boundaries end-to-end.
      std::string s = "{\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":\"";
      for (int i = 0; i < 10000; i++) s += (char)('a' + (i % 26));
      s += "\"}}]}";
      *out = clone(s.c_str(), &n); outLen = n; return 200;
    }
    if (gMode == M_LLM_EXACT) {
      // content is EXACTLY AI_REPLY_LEN-1 chars - a perfect fit, so the parser
      // must report it COMPLETE (no false "clipped" log). (v1.8.1 + B4 limit.)
      std::string s = "{\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":\"";
      for (int i = 0; i < (int)AI_REPLY_LEN - 1; i++) s += 'q';
      s += "\"}}]}";
      *out = clone(s.c_str(), &n); outLen = n; return 200;
    }
    if (gMode == M_LLM_BODY_TRUNC) {
      // Body that a too-small transport cap would cut: the JSON never closes.
      // The soft parser must NOT mask this as a length clip - it is a genuinely
      // damaged reply and must fail with -933. (B4 limit test.)
      std::string s = "{\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":\"";
      for (int i = 0; i < 200; i++) s += 'x';
      // no closing quotes / braces: the download was cut mid-value
      *out = clone(s.c_str(), &n); outLen = n; return 200;
    }
    *out = clone("{\"choices\":[{\"message\":{\"role\":\"assistant\","
                 "\"content\":\"The capital of France is Paris.\"}}]}", &n);
    outLen = n;
    return 200;
  }
  if (isTts) {
    // v1.12.0: the 2x-length, pause-packed render Groq Orpheus returned live
    // 2026-12-05 ("2 plus 2 equals 4." as ~10.1 s vs 5.28 s normal). The mock
    // reply text is 30 chars, so a REAL 2x draw is ~20 s; alternating 0.5 s
    // speech / 0.5 s dead air gives ~50% quiet AND crosses the v1.14.1
    // per-char cadence bound (30*550 = 16.5 s). (A 2 s clip would NOT trip
    // the fixed rule — that was the hannah-style misfire.)
    auto makePausePacked = [](uint32_t& lenOut) -> uint8_t* {
      const uint32_t rate = 16000;
      const uint32_t n = rate * 20;               // 20 s
      uint8_t* w = (uint8_t*)malloc(kWavHeaderSize + n * 2);
      wavBuildHeader(w, rate, 1, 16, n * 2);
      int16_t* pcm = (int16_t*)(w + kWavHeaderSize);
      for (uint32_t i = 0; i < n; i++) {
        const uint32_t c = i % rate;              // 1 s cycle
        pcm[i] = (c < rate / 2) ? ((i % 40 < 20) ? 4000 : -4000)   // 0.5 s speech
                                : 20;             // 0.5 s padding noise floor
      }
      lenOut = kWavHeaderSize + n * 2;
      return w;
    };
    if (gMode == M_TTS_TRANSPORT) { *out = nullptr; outLen = 0; return -1; }
    if (gMode == M_TTS_429)       { *out = nullptr; outLen = 0; return 429; }
    if (gMode == M_TTS_ANOMALY_ALWAYS) { *out = makePausePacked(n); outLen = n; return 200; }
    if (gMode == M_TTS_ANOMALY_THEN_OK) {
      // Draw counter: gCalls already holds THIS call, so the first TTS draw is
      // count==1 -> anomalous, later draws fall through to the normal default.
      uint32_t draws = 0;
      for (size_t i = 0; i < gCalls.size(); i++)
        if (gCalls[i].url.find("/audio/speech") != std::string::npos) draws++;
      if (draws == 1) { *out = makePausePacked(n); outLen = n; return 200; }
    }
    if (gMode == M_TTS_SHORT) {                      // below kWavHeaderSize+16 -> rejected
      *out = (uint8_t*)malloc(40);
      memset(*out, 0, 40);
      outLen = 40;
      return 200;
    }
    if (gMode == M_TTS_JUST_SMALL) {                 // EXACTLY at the reject boundary
      const uint32_t total = kWavHeaderSize + 16;    // guard rejects <= this
      uint8_t* w = (uint8_t*)malloc(total);
      memset(w, 0, total);
      wavBuildHeader(w, 16000, 1, 16, 16);
      *out = w; outLen = total; return 200;
    }
    if (gMode == M_TTS_JUST_BIG) {                   // ONE byte over the boundary: accepted
      const uint32_t total = kWavHeaderSize + 17;
      uint8_t* w = (uint8_t*)malloc(total);
      memset(w, 0, total);
      wavBuildHeader(w, 16000, 1, 16, 17);
      *out = w; outLen = total; return 200;
    }
    if (gMode == M_TTS_MAX) {                        // a WAV filling AI_TTS_WAV_CAP exactly (2 MB)
      const uint32_t dat = AI_TTS_WAV_CAP - kWavHeaderSize;
      uint8_t* w = (uint8_t*)malloc(AI_TTS_WAV_CAP);
      memset(w, 0, AI_TTS_WAV_CAP);
      wavBuildHeader(w, 16000, 1, 16, dat);
      *out = w; outLen = AI_TTS_WAV_CAP; return 200;
    }
    const uint32_t dat = 6400;
    const uint32_t total = kWavHeaderSize + dat;
    uint8_t* w = (uint8_t*)malloc(total);
    memset(w, 0, total);
    wavBuildHeader(w, 16000, 1, 16, dat);
    *out = w;
    outLen = total;
    return 200;
  }
  (void)cap;                                        // cap never exceeded by canned bodies
  *out = clone("{\"error\":\"not found\"}", &n);
  outLen = n;
  return 404;
}

static int mockPost(const char* url, const uint8_t* body, uint32_t bodyLen, const char* ctype,
                    const char* authKey, uint32_t cap, uint8_t** out, uint32_t& outLen) {
  (void)ctype; (void)authKey;
  return mockRequest(url, body, bodyLen, cap, out, outLen);
}

static int mockPostHdr(const char* url, const uint8_t* body, uint32_t bodyLen, const char* ctype,
                       const char* hdrName, const char* hdrValue, uint32_t cap,
                       uint8_t** out, uint32_t& outLen) {
  (void)ctype; (void)hdrName; (void)hdrValue;
  return mockRequest(url, body, bodyLen, cap, out, outLen);
}

// ===========================================================================
// log capture + test plumbing
// ===========================================================================

static std::vector<std::string> gLogs;
static void mockLog(const char* tag, const char* msg) { gLogs.push_back(std::string(tag) + " " + msg); }
static bool logHas(const char* needle) {
  for (size_t i = 0; i < gLogs.size(); i++)
    if (gLogs[i].find(needle) != std::string::npos) return true;
  return false;
}

static AiPipeCfg baseCfg() {
  AiPipeCfg c{};
  c.apiBase   = "https://api.groq.com/openai/v1";
  c.sttProv   = "";
  c.sttRegion = "westus";             // non-empty: apiAzureSttUrl() needs it
  c.aiKey     = "gsk_TEST";
  c.sttModel  = "whisper-large-v3-turbo";
  c.chatModel = "openai/gpt-oss-20b";
  c.ttsModel  = "canopylabs/orpheus-v1-english";
  c.ttsVoice  = "troy";
  c.sysPrompt = "You are a friendly assistant.";
  c.azureKey  = "AZURE_SPEECH_KEY";
  // C1: default to the registry LOW tier (null -> echo) + the free-policy gate.
  c.entry     = nullptr;
  c.allowPaid = false;
  return c;
}

static void makeWav(uint8_t* buf, uint32_t* len) {
  const uint32_t dat = 3200;
  memset(buf, 0, kWavHeaderSize + dat);
  wavBuildHeader(buf, 16000, 1, 16, dat);
  *len = kWavHeaderSize + dat;
}

// Runs the REAL pipeline against the mock transport; returns the HTTP/code.
// `rtcOut` (nullable) receives the RTC crash-sentinel bytes the pipeline stamps
// per hop ("STT"/"LLM"/"TTS"), so tests can assert the sentinel is correct.
static int run(MockMode mode, AiPipeCfg cfg,
               char* user, size_t ucap, char* reply, size_t rcap,
               uint8_t** wavOut, uint32_t& wavLen, char* rtcOut = nullptr,
               char* tierOut = nullptr, size_t tierCap = 0) {
  gMode = mode;
  gCalls.clear();
  gLogs.clear();
  gNow = 100000;
  volatile const char* hop = "";
  char rtc[4] = { '-', '\0' };
  AiPlat plat = { mockNowMs, mockAlloc, mockRand };
  AiHttp http = { mockPost, mockPostHdr };
  uint8_t wavbuf[8 + kWavHeaderSize + 3200];
  uint32_t wavLenIn = 0;
  makeWav(wavbuf, &wavLenIn);
  *wavOut = nullptr; wavLen = 0;
  const int code = aiPipeRun(cfg, hop, rtc, mockLog, plat, http,
                             wavbuf, wavLenIn,
                             user, ucap, reply, rcap, wavOut, wavLen,
                             tierOut, tierCap);
  if (rtcOut) { rtcOut[0] = rtc[0]; rtcOut[1] = rtc[1]; rtcOut[2] = rtc[2]; rtcOut[3] = rtc[3]; }
  return code;
}

// ===========================================================================
// tests
// ===========================================================================

void test_pipeline_openai_ok(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(wo != nullptr);
  TEST_ASSERT_TRUE(wl > kWavHeaderSize);
  TEST_ASSERT_EQUAL_STRING("the capital of france is paris", u);   // STT parsed
  TEST_ASSERT_TRUE(strstr(r, "Paris") != nullptr);                  // LLM parsed
  // exactly 3 HTTP calls in the right order
  TEST_ASSERT_EQUAL_UINT32(3, gCalls.size());
  TEST_ASSERT_TRUE(gCalls[0].url.find("/audio/transcriptions") != std::string::npos);
  TEST_ASSERT_TRUE(gCalls[1].url.find("/chat/completions") != std::string::npos);
  TEST_ASSERT_TRUE(gCalls[2].url.find("/audio/speech") != std::string::npos);
  // hop logging (per-hop + pipeline total) comes from the REAL code
  TEST_ASSERT_TRUE(logHas("STT ok (openai)"));
  TEST_ASSERT_TRUE(logHas("LLM ok"));
  TEST_ASSERT_TRUE(logHas("speech ok"));
  TEST_ASSERT_TRUE(logHas("pipeline ok in"));               // total = real wall clock
  TEST_ASSERT_TRUE(logHas("(stt +7, llm +7, tts +7)"));    // per-hop stays hop-local
  free(wo);
}

// v1.13.0: the TTS hop prepends the Orpheus "[fast]" cadence direction to the
// SPOKEN text only — the provider hears "[fast] The capital of France is Paris."
// while the WRITTEN reply handed to the caller (and shown in the transcript)
// stays clean. Live evidence behind the fix: "2 plus 2 equals 4." renders 5.28 s
// plain vs 3.12 s with the direction (verified live 2026-12-05).
void test_tts_body_carries_speed_hint_but_reply_is_clean(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_EQUAL_UINT32(3, gCalls.size());
  // The TTS request body must carry the hint right before the reply
  // ("The capital of France is Paris." is the M_OK LLM content).
  const std::string& ttsBody = gCalls[2].body;
  TEST_ASSERT_TRUE(ttsBody.find("\"input\":\"[fast] The capital of France is Paris.\"")
                   != std::string::npos);
  // The written reply (transcript text) must NOT contain the hint.
  TEST_ASSERT_NULL(strstr(r, "[fast]"));
  TEST_ASSERT_TRUE(strstr(r, "The capital of France is Paris.") != nullptr);
  free(wo);
}

// v1.14.0: cfg.ttsHint overrides the module default direction (the `ttshint`
// serial command path) — the TTS body must carry the runtime-selected tag.
void test_tts_hint_override_via_cfg(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.ttsHint = "[cheerful] ";            // runtime `ttshint cheerful`
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(gCalls[2].body.find("\"input\":\"[cheerful] The capital of France is Paris.\"")
                   != std::string::npos);
  TEST_ASSERT_NULL(strstr(r, "[cheerful]"));            // written reply stays clean
  free(wo);
}

// v1.14.0: an EXPLICIT empty cfg.ttsHint disables the direction entirely —
// the provider hears the plain reply, no bracket tag at all.
void test_tts_hint_disabled_when_empty(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.ttsHint = "";                         // runtime `ttshint none`
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  const std::string& body = gCalls[2].body;
  TEST_ASSERT_TRUE(body.find("\"input\":\"The capital of France is Paris.\"") != std::string::npos);
  TEST_ASSERT_FALSE(body.find("\"input\":\"[") != std::string::npos);  // no direction tag at all
  free(wo);
}

// v1.14.0: the direction is Orpheus-specific — a NON-Orpheus TTS model must
// never receive the bracket tag (it would be spoken literally).
void test_tts_hint_not_applied_to_non_orpheus(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.ttsHint  = "[fast] ";
  cfg.ttsModel = "elevenlabs/flash-v2";     // a future non-Orpheus provider
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  const std::string& body = gCalls[2].body;
  TEST_ASSERT_FALSE(body.find("[fast]") != std::string::npos);
  TEST_ASSERT_TRUE(body.find("\"input\":\"The capital of France is Paris.\"") != std::string::npos);
  free(wo);
}


void test_pipeline_azure_ok(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.sttProv = "azure"; cfg.sttRegion = "westus";
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_EQUAL_STRING("bonjour tout le monde", u);   // DisplayText parsed
  TEST_ASSERT_TRUE(wo != nullptr);
  TEST_ASSERT_TRUE(logHas("STT ok (azure)"));
  // azure request went to the native recognizer URL, not OpenAI multipart
  TEST_ASSERT_TRUE(gCalls[0].url.find("stt.speech.microsoft.com") != std::string::npos);
  free(wo);
}

void test_pipeline_gcp_ok(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.sttProv = "gcp";
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_EQUAL_STRING("hello from gcp", u);
  TEST_ASSERT_TRUE(logHas("STT ok (gcp)"));
  TEST_ASSERT_TRUE(gCalls[0].url.find("speech.googleapis.com") != std::string::npos);
  free(wo);
}

void test_stt_401_rejected_with_snippet(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_401, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_EQUAL_INT(401, code);                  // raw provider code for 4xx
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("STT failed (openai): code 401"));
  TEST_ASSERT_TRUE(logHas("Unauthorized"));           // >=400 body snippet surfaced
}

void test_stt_missing_text_rejected(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_EMPTY, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_EQUAL_INT(-921, code);
  TEST_ASSERT_TRUE(logHas("STT failed (openai): code 200"));
}

void test_llm_429_surfaces_code_and_body(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_LLM_429, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_EQUAL_INT(429, code);                  // provider code returned as-is
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("LLM failed: code 429"));
  TEST_ASSERT_TRUE(logHas("rate limited"));          // LLM failures DO print the body now
}

// v1.39.0 ON-DEVICE CRASH: main.cpp declared `AiPipeCfg cfg;` (default-init)
// and never set ttsProv / apiTtsAzure / apiTtsGcp, so on the board they were
// stack garbage and the TTS hop crashed. Every other test here uses
// `AiPipeCfg c{}` (zeroed), which is why the suite stayed green. This test
// default-inits a cfg on top of POISONED memory, exactly like the device
// stack, and requires every field to come out safe.
void test_cfg_default_init_is_safe(void) {
  alignas(AiPipeCfg) unsigned char raw[sizeof(AiPipeCfg)];
  memset(raw, 0xA5, sizeof(raw));
  AiPipeCfg* c = new (raw) AiPipeCfg;          // default-init, NOT value-init
  TEST_ASSERT_NULL(c->apiBase);   TEST_ASSERT_NULL(c->apiStt);
  TEST_ASSERT_NULL(c->apiChat);   TEST_ASSERT_NULL(c->apiTts);
  TEST_ASSERT_NULL(c->sttProv);   TEST_ASSERT_NULL(c->sttRegion);
  TEST_ASSERT_NULL(c->sttKey);    TEST_ASSERT_NULL(c->chatKey);
  TEST_ASSERT_NULL(c->ttsKey);    TEST_ASSERT_NULL(c->aiKey);
  TEST_ASSERT_NULL(c->ttsProv);   TEST_ASSERT_NULL(c->apiTtsAzure);
  TEST_ASSERT_NULL(c->apiTtsGcp); TEST_ASSERT_NULL(c->sttModel);
  TEST_ASSERT_NULL(c->chatModel); TEST_ASSERT_NULL(c->ttsModel);
  TEST_ASSERT_NULL(c->ttsVoice);  TEST_ASSERT_NULL(c->sysPrompt);
  TEST_ASSERT_NULL(c->ttsHint);   TEST_ASSERT_NULL(c->azureKey);
  TEST_ASSERT_NULL(c->entry);     TEST_ASSERT_FALSE(c->allowPaid);
  TEST_ASSERT_EQUAL_UINT32(0, c->budgetMs);
  TEST_ASSERT_NULL(c->llmCds); TEST_ASSERT_NULL(c->ttsCds); TEST_ASSERT_NULL(c->sttCds);
  c->~AiPipeCfg();
}

// v1.39.0: the full pipeline with the TTS provider fields left UNSET (nullptr,
// what a caller that forgets them now gets) must still speak via Groq.
void test_tts_provider_fields_unset_still_speaks(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.ttsProv = nullptr; cfg.apiTtsAzure = nullptr; cfg.apiTtsGcp = nullptr;
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_NOT_NULL(wo);
  free(wo);
}

// v1.39.0: a failed TTS POST (no body) must fail the job cleanly - it used to
// dereference a NULL local and reset the board right after "LLM ok".
void test_tts_transport_failure_no_crash(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_TTS_TRANSPORT, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code < 0);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("TTS failed: code -1"));
}

// v1.39.0: a retryable TTS failure (429) freed the request body twice.
void test_tts_429_no_double_free(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_TTS_429, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_EQUAL_INT(429, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("TTS failed: code 429"));
}

// (v1.40.0) TTS-only continuation: one more chunk through the same chain.
void test_ai_tts_run_speaks_a_chunk(void) {
  gMode = M_OK; gCalls.clear(); gLogs.clear(); gNow = 100000;
  AiPlat plat = { mockNowMs, mockAlloc, mockRand };
  AiHttp http = { mockPost, mockPostHdr };
  AiPipeCfg cfg = baseCfg();
  volatile const char* hop = "";
  char rtc[4] = "-";
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const char* text = "This is the second part of a long answer.";
  const int code = aiTtsRun(cfg, hop, rtc, mockLog, plat, http,
                            text, strlen(text), &wo, wl);
  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_NOT_NULL(wo);
  TEST_ASSERT_TRUE(wl > kWavHeaderSize);
  TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)gCalls.size());          // TTS only: no STT/LLM
  TEST_ASSERT_TRUE(gCalls[0].url.find("/audio/speech") != std::string::npos);
  TEST_ASSERT_EQUAL_STRING("TTS", (const char*)hop);
  free(wo);
}

void test_ai_tts_run_rejects_empty_text(void) {
  gMode = M_OK; gCalls.clear(); gLogs.clear(); gNow = 100000;
  AiPlat plat = { mockNowMs, mockAlloc, mockRand };
  AiHttp http = { mockPost, mockPostHdr };
  AiPipeCfg cfg = baseCfg();
  volatile const char* hop = "";
  uint8_t* wo = nullptr; uint32_t wl = 0;
  TEST_ASSERT_EQUAL_INT(-943, aiTtsRun(cfg, hop, nullptr, mockLog, plat, http,
                                       "", 0, &wo, wl));
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)gCalls.size());
}

void test_tts_short_body_rejected(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_TTS_SHORT, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_EQUAL_INT(-943, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("TTS failed: code 200"));
}

// v1.6.0 regression: a genuinely long reply used to return -933 (the 112-byte
// extract buffer failed) or -941 (the 1 KB TTS body builder failed). Now: the
// reply is clipped to AI_REPLY_LEN and everything downstream still completes.
void test_llm_long_reply_survives_pipeline(void) {
  char u[AI_TEXT_LEN], r[AI_REPLY_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_LLM_LONG, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);          // was -933
  TEST_ASSERT_EQUAL_UINT32(AI_REPLY_LEN - 1, (uint32_t)strlen(r));  // clipped, kept
  TEST_ASSERT_TRUE(wo != nullptr);                      // TTS still produced audio
  TEST_ASSERT_TRUE(wl > kWavHeaderSize);
  // the TTS hop received a body capped at the provider-safe spoken length
  // (v1.40.0) the pipeline speaks only the FIRST chunk (<= AI_TTS_CHUNK chars)
  TEST_ASSERT_TRUE(gCalls[2].bodyLen < AI_TTS_CHUNK * 2 + 256);
  TEST_ASSERT_TRUE(logHas("LLM reply clipped"));
  TEST_ASSERT_TRUE(logHas("speaking in parts: first"));
  free(wo);
}

// B4 limit test: an STT transcript LONGER than AI_TEXT_LEN (112) must be refused
// (-921), NOT silently truncated - the user's own question is never cut before
// it reaches the LLM.
void test_stt_transcript_overflow_rejected(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN], rtc[4];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_OVERFLOW, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl, rtc);

  TEST_ASSERT_EQUAL_INT(-921, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("STT failed (openai): code 200"));
  TEST_ASSERT_EQUAL_STRING("STT", rtc);          // sentinel: died in the STT hop
}

// B4 limit test: an LLM body truncated by the transport (JSON never closes) is a
// REAL failure - the soft parser must not mask it as a length clip.
void test_llm_body_truncated_fails_with_sentinel(void) {
  char u[AI_TEXT_LEN], r[AI_REPLY_LEN], rtc[4];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_LLM_BODY_TRUNC, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl, rtc);

  TEST_ASSERT_EQUAL_INT(-933, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("LLM failed: code 200"));
  TEST_ASSERT_FALSE(logHas("LLM reply clipped"));   // truncation is NOT a clip
  TEST_ASSERT_EQUAL_STRING("LLM", rtc);             // sentinel: died in the LLM hop
}

// A reply that fills the reply buffer EXACTLY (AI_REPLY_LEN-1 chars) is complete,
// not clipped: no truncation log, and the whole text survives to the TTS hop.
void test_llm_reply_exact_fill(void) {
  char u[AI_TEXT_LEN], r[AI_REPLY_LEN], rtc[4];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_LLM_EXACT, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl, rtc);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_EQUAL_UINT32(AI_REPLY_LEN - 1, (uint32_t)strlen(r));
  TEST_ASSERT_FALSE(logHas("LLM reply clipped"));   // exact fit is NOT a clip
  TEST_ASSERT_TRUE(wo != nullptr);
  TEST_ASSERT_EQUAL_STRING("TTS", rtc);             // sentinel: finished at the TTS hop
  free(wo);
}

// B4 limit test: the exact min-playable boundary of the TTS reply. The guard
// rejects ttsLen <= kWavHeaderSize+16, so 44+16 must fail (-943) and 44+17 must
// pass (200).
void test_tts_min_playable_boundary(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  int code = run(M_TTS_JUST_SMALL, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_EQUAL_INT(-943, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("TTS failed: code 200"));

  code = run(M_TTS_JUST_BIG, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(wo != nullptr);
  TEST_ASSERT_EQUAL_UINT32(kWavHeaderSize + 17, wl);
  free(wo);
}

// The BIG end of the voice cap: a WAV that fills AI_TTS_WAV_CAP (2 MB) exactly
// must be accepted. Proves the 2 MB buffer math end-to-end (ASan checks every
// byte; if an off-by-one wrote past the cap, the gate fails).
void test_tts_wav_at_max_cap_accepted(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_TTS_MAX, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(wo != nullptr);
  TEST_ASSERT_EQUAL_UINT32(AI_TTS_WAV_CAP, wl);
  free(wo);
}

// v1.12.0 content-anomaly retry: the first TTS draw is the pause-packed 2x
// render (wavAnomalous) and the second is normal — the pipeline must POST the
// request twice and hand back the GOOD draw for playback.
void test_tts_content_anomaly_retries_once(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_TTS_ANOMALY_THEN_OK, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(wo != nullptr);
  const size_t ttsPosts = std::count_if(gCalls.begin(), gCalls.end(),
    [](const Call& c) { return c.url.find("/audio/speech") != std::string::npos; });
  TEST_ASSERT_EQUAL_UINT32(2, (uint32_t)ttsPosts);        // initial + retry
  TEST_ASSERT_EQUAL_UINT32(kWavHeaderSize + 6400, wl);    // the NORMAL draw won
  TEST_ASSERT_TRUE(logHas("TTS content anomaly (pause-packed/short render) - retrying once"));
  TEST_ASSERT_TRUE(logHas("speech ok:"));
  free(wo);
}

// When BOTH draws are anomalous the job still succeeds: the pipeline plays the
// second draw instead of failing the whole question with a hard error.
void test_tts_content_anomaly_both_draws_plays_second(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_TTS_ANOMALY_ALWAYS, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(wo != nullptr);
  const size_t ttsPosts = std::count_if(gCalls.begin(), gCalls.end(),
    [](const Call& c) { return c.url.find("/audio/speech") != std::string::npos; });
  TEST_ASSERT_EQUAL_UINT32(2, (uint32_t)ttsPosts);
  TEST_ASSERT_EQUAL_UINT32(kWavHeaderSize + 16000 * 20 * 2, wl);  // pause-packed (20 s)
  TEST_ASSERT_TRUE(logHas("TTS content still anomalous - playing anyway (2nd draw)"));
  free(wo);
}

// A normal draw is played with exactly ONE TTS POST (no retry, no extra calls):
// pins the guard so the retry can never fire on healthy content.
void test_tts_normal_content_no_retry(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(wo != nullptr);
  const size_t ttsPosts = std::count_if(gCalls.begin(), gCalls.end(),
    [](const Call& c) { return c.url.find("/audio/speech") != std::string::npos; });
  TEST_ASSERT_EQUAL_UINT32(1, (uint32_t)ttsPosts);
  TEST_ASSERT_EQUAL_UINT32(3, gCalls.size());           // STT + LLM + TTS exactly
  TEST_ASSERT_FALSE(logHas("TTS content anomaly"));
  free(wo);
}

void test_hop_logging_has_per_hop_timings(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  // per-hop "+N ms" lines are HOP-LOCAL (mock clock +7 ms per call): note the
  // LLM "ok" line does NOT include the STT time - that was the old bug.
  TEST_ASSERT_TRUE(logHas("STT ok (openai): code 200 | +7 ms"));
  TEST_ASSERT_TRUE(logHas("LLM ok: code 200 | +7 ms"));
  TEST_ASSERT_TRUE(logHas("speech ok: 6444 B wav | +7 ms"));
  TEST_ASSERT_TRUE(logHas("pipeline ok in"));               // total = real wall clock
  TEST_ASSERT_TRUE(logHas("(stt +7, llm +7, tts +7)"));    // per-hop stays hop-local
  free(wo);
}

void test_input_wav_is_uploaded_header_and_all(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);
  const uint32_t wavLenExp = kWavHeaderSize + 3200;

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  // the STT multipart body must contain the whole recorded WAV (header + PCM)
  // plus the multipart prefix/suffix overhead (a few hundred bytes).
  TEST_ASSERT_TRUE(gCalls[0].bodyLen >= wavLenExp);
  TEST_ASSERT_TRUE(gCalls[0].bodyLen <= wavLenExp + 1024);
  free(wo);
}

void test_no_hop_run_when_transport_absent(void) {
  // A null transport simply must not crash: give a mock that returns -1.
  // (The device always passes aiHttpDevice(); this is a defensive check.)
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  gMode = M_OK;
  gCalls.clear(); gLogs.clear(); gNow = 500;
  volatile const char* hop = "";
  char rtc[4] = { '-', '\0' };
  AiPlat plat = { mockNowMs, mockAlloc, mockRand };
  AiHttp http = { nullptr, nullptr };              // both NULL -> forced transport error
  uint8_t wavbuf[8 + kWavHeaderSize + 3200];
  uint32_t wavLenIn = 0;
  makeWav(wavbuf, &wavLenIn);
  const int code = aiPipeRun(baseCfg(), hop, rtc, mockLog, plat, http,
                             wavbuf, wavLenIn, u, sizeof(u), r, sizeof(r), &wo, wl,
                             nullptr, 0);   // C2: no tierUsed expected on a transport-less run
  TEST_ASSERT_TRUE(code < 0);                       // no crash, clean negative code
}

// ===========================================================================
// C1 failover wiring (ROADMAP-hardening Track C): the STT hop must drive
// aiClassify + aiNextEligible + cooldowns from the REAL pipeline code (device
// code on the build) and complete the session when the primary is refused.
// ===========================================================================

// A simulated STT 429 on the primary (groq / OpenAI-multipart) FAILS OVER to
// azure and the full STT->LLM->TTS session completes.
void test_stt_429_fails_over_to_azure(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_GROQ_429, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);              // session completes
  TEST_ASSERT_EQUAL_UINT32(4, gCalls.size());               // groq(429)+azure+llm+tts
  TEST_ASSERT_TRUE(gCalls[0].url.find("api.groq.com") != std::string::npos);
  TEST_ASSERT_TRUE(gCalls[1].url.find("stt.speech.microsoft.com") != std::string::npos);
  TEST_ASSERT_TRUE(logHas("STT failed (openai): code 429"));    // attempt was logged
  TEST_ASSERT_TRUE(logHas("failover: STT groq failed (retryable)"));
  TEST_ASSERT_TRUE(logHas("STT ok (azure)"));                   // azure answered
  TEST_ASSERT_EQUAL_STRING("bonjour tout le monde", u);
  free(wo);
}

// A simulated TRANSPORT refusal (HTTP -1 = AI_RES_TRANSPORT) on the primary is
// the live Groq `connection refused` case (2026-11-29): it must also fail over.
void test_stt_transport_refusal_fails_over_to_azure(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_TRANSPORT, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);              // session completes
  TEST_ASSERT_TRUE(gCalls[1].url.find("stt.speech.microsoft.com") != std::string::npos);
  TEST_ASSERT_TRUE(logHas("failover: STT groq failed (transport)"));
  TEST_ASSERT_TRUE(logHas("STT ok (azure)"));
  free(wo);
}

// When EVERY eligible STT adapter is refused, the raw transport code (-1)
// surfaces — never a fabricated -9xx — and each hop's failover is logged.
void test_stt_all_candidates_refused_returns_transport(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_TRANSPORT_ALL, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_EQUAL_INT(-1, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("failover: STT groq failed (transport)"));
  TEST_ASSERT_TRUE(logHas("failover: STT azure failed (transport)"));
  TEST_ASSERT_TRUE(logHas("failover: STT gcp failed (transport)"));
}

// An LLM transport refusal (`HTTP -1`) is classified retryable, the provider is
// cooled down, and the raw code surfaces — never a fabricated -9xx.
void test_llm_transport_surfaces_cleanly(void) {
  char u[AI_TEXT_LEN], r[AI_REPLY_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_LLM_TRANSPORT, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_EQUAL_INT(-1, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("LLM failed: code -1"));
  TEST_ASSERT_TRUE(logHas("failover: LLM groq retryable (transport)"));
}

// The tier entry routes each step through aiEndpointFor: oracle -> STT stays on
// Groq, LLM goes to OpenRouter, TTS follows the tier (Groq backbone).
void test_tier_entry_routes_llm_to_its_provider(void) {
  static ModelEntry oracle = modelByName("oracle");
  AiPipeCfg cfg = baseCfg();
  cfg.entry    = &oracle;
  cfg.apiChat  = "https://openrouter.ai/api/v1";
  cfg.chatKey  = "sk-or-test";
  cfg.chatModel = oracle.llm;                     // nvidia/...:free
  char u[AI_TEXT_LEN], r[AI_REPLY_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(gCalls[0].url.find("api.groq.com") != std::string::npos);   // STT stays Groq
  TEST_ASSERT_TRUE(gCalls[1].url.find("openrouter.ai") != std::string::npos);  // LLM on OpenRouter
  TEST_ASSERT_TRUE(gCalls[2].url.find("/audio/speech") != std::string::npos);
  free(wo);
}

// The oracle tier's `:free` primary stays ELIGIBLE under allowPaid=false (the
// model gate, not the provider gate). (Host test guards the C1 policy.)
void test_oracle_free_model_eligible_under_allow_paid_false(void) {
  static ModelEntry oracle = modelByName("oracle");
  AiPipeCfg cfg = baseCfg();
  cfg.entry    = &oracle;
  cfg.apiChat  = "https://openrouter.ai/api/v1";
  cfg.chatKey  = "sk-or-test";
  cfg.chatModel = oracle.llm;
  cfg.allowPaid = false;
  char u[AI_TEXT_LEN], r[AI_REPLY_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(gCalls[1].url.find("openrouter.ai") != std::string::npos);
  free(wo);
}

// A PAID LLM model (the future C3 backup, deepseek) is GATED by allowPaid=false
// BEFORE any network call: clean -934, no request ever leaves the chip.
void test_paid_llm_model_gated_when_allow_paid_false(void) {
  static ModelEntry oracle = modelByName("oracle");
  AiPipeCfg cfg = baseCfg();
  cfg.entry     = &oracle;
  cfg.chatKey   = "sk-or-test";
  cfg.chatModel = "deepseek/deepseek-v4-flash";   // the paid backup (ai-chain.json)
  char u[AI_TEXT_LEN], r[AI_REPLY_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_EQUAL_INT(-934, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("no eligible provider"));
  TEST_ASSERT_EQUAL_UINT32(1, gCalls.size());     // STT ran, LLM never attempted
}


// (the lib's non-stub build references them strongly). Empty is correct: this
// suite keeps all state in file-scope globals that each `run()` call resets.
// ===========================================================================
// C2 spoken-name routing (ROADMAP-hardening Track C): `name_extractor` is wired
// into the REAL pipeline — after STT, a leading registry name in the transcript
// routes THIS question to that tier before the LLM hop (device code, not just a
// module test). Anonymous questions keep the armed default tier. `tierUsed`
// reports the tier that actually answered so the transcript can label it.
// ===========================================================================

// Armed default = LOW/echo model; the spoken "atlas, ..." must win for this
// question (the C2 one-shot route, the same effective model `model atlas`
// would arm).
void test_spoken_atlas_routes_question_to_tier(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN], tier[16];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_NAME_ATLAS, baseCfg(), u, sizeof(u), r, sizeof(r),
                       &wo, wl, nullptr, tier, sizeof(tier));

  TEST_ASSERT_TRUE(code >= 200 && code < 400);                    // session completes
  TEST_ASSERT_EQUAL_STRING("atlas", tier);                        // per-question tier reported
  TEST_ASSERT_EQUAL_STRING("what is the capital of france?", u);  // leading name stripped
  // The LLM hop used the ATLAS model, NOT the armed echo (20b) default:
  TEST_ASSERT_TRUE(gCalls[1].body.find("\"model\":\"openai/gpt-oss-120b\"") != std::string::npos);
  TEST_ASSERT_TRUE(gCalls[1].body.find("openai/gpt-oss-20b") == std::string::npos);
  TEST_ASSERT_TRUE(gCalls[1].body.find("what is the capital of france?") != std::string::npos);
  TEST_ASSERT_TRUE(logHas("tier: spoke \"atlas\" -> atlas"));
  free(wo);
}

void test_anonymous_question_stays_on_default_tier(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN], tier[16];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, baseCfg(), u, sizeof(u), r, sizeof(r),
                       &wo, wl, nullptr, tier, sizeof(tier));

  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_EQUAL_STRING("", tier);                             // no spoken tier -> default
  TEST_ASSERT_EQUAL_STRING("the capital of france is paris", u);  // full text untouched
  TEST_ASSERT_TRUE(gCalls[1].body.find("\"model\":\"openai/gpt-oss-20b\"") != std::string::npos);
  TEST_ASSERT_FALSE(logHas("tier: spoke"));                       // nothing was routed
  free(wo);
}

// No persisted OpenRouter base — the routed tier must still hop to ITS OWN
// provider (base + `:free` model) and stay eligible under allowPaid=false.
void test_spoken_oracle_routes_to_openrouter_free(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.chatKey = "sk-or-test";
  cfg.allowPaid = false;
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN], tier[16];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_NAME_ORACLE, cfg, u, sizeof(u), r, sizeof(r),
                       &wo, wl, nullptr, tier, sizeof(tier));

  TEST_ASSERT_TRUE(code >= 200 && code < 400);                    // :free eligible under the free policy
  TEST_ASSERT_EQUAL_STRING("oracle", tier);
  TEST_ASSERT_EQUAL_STRING("explain gravity in one sentence", u);
  TEST_ASSERT_TRUE(gCalls[1].url.find("openrouter.ai") != std::string::npos);
  TEST_ASSERT_TRUE(gCalls[1].body.find("\"model\":\"nvidia/nemotron-3-ultra-550b-a55b:free\"") != std::string::npos);
  TEST_ASSERT_TRUE(gCalls[1].body.find("openai/gpt-oss-20b") == std::string::npos);
  TEST_ASSERT_TRUE(logHas("tier: spoke \"oracle\" -> oracle"));
  free(wo);
}

// ===========================================================================
// C3 mid-pipeline failover policy (ROADMAP-hardening Track C) — the THINK
// budget guard + session-scoped cooldown RESET timing, driven through the REAL
// pipeline. The mock clock advances +7 ms per call, so every timing below is
// deterministic: tStart = 100007, one STT attempt = +14 ms, one LLM attempt =
// +14 ms, one TTS attempt = +14 ms.
// ===========================================================================

// The budget guard must stop the pipeline BEFORE the next hop once the
// wall-clock budget (THINK_TIMEOUT_MS 40 s on device) is spent: with a 15 ms
// budget the STT hop fits (14 ms) but the LLM hop must not start.
void test_budget_guard_aborts_mid_pipeline(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.budgetMs = 15;
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN], rtc[4];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl, rtc);

  TEST_ASSERT_EQUAL_INT(-929, code);            // AI_BUDGET_EXCEEDED
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_EQUAL_UINT32(1, gCalls.size());   // STT only — LLM never attempted
  TEST_ASSERT_TRUE(gCalls[0].url.find("/audio/transcriptions") != std::string::npos);
  TEST_ASSERT_TRUE(logHas("failover: budget guard - deadline reached in LLM hop"));
  TEST_ASSERT_EQUAL_STRING("LLM", rtc);         // sentinel: died at the LLM gate
}

// Even a hop that COULD fail over must respect the budget: groq 429s, but the
// guard trips before azure can be tried -> -929, not a further network call.
// (Mock clock: the STT attempt lands at ~14 ms elapsed; the failover step after
// it would start at ~35 ms — so a 20 ms budget lets the attempt run but stops
// the failover.)
void test_budget_guard_stops_stt_failover(void) {
  AiPipeCfg cfg = baseCfg();
  cfg.budgetMs = 20;
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN], rtc[4];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_STT_GROQ_429, cfg, u, sizeof(u), r, sizeof(r), &wo, wl, rtc);

  TEST_ASSERT_EQUAL_INT(-929, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_EQUAL_UINT32(1, gCalls.size());   // groq attempted, azure NOT tried
  TEST_ASSERT_TRUE(gCalls[0].url.find("api.groq.com") != std::string::npos);
  TEST_ASSERT_TRUE(logHas("failover: budget guard - deadline reached in STT hop"));
  TEST_ASSERT_EQUAL_STRING("STT", rtc);
}

// Cooldown RESET timing via cfg.sttCds (session-scoped): a 429 SETS groq's
// window, the NEXT run skips the cooling provider (azure answers first), and a
// SUCCESS CLEARS the window so a recovered provider never sits in stale backoff.
void test_stt_cooldowns_session_scoped_and_cleared_on_success(void) {
  AiSttCooldowns cds = {};
  AiPipeCfg cfg = baseCfg();
  cfg.sttCds = &cds;
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;

  // phase 1: groq 429 -> the SESSION window is set (survives this run)
  int code = run(M_STT_GROQ_429, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code >= 200 && code < 400);              // failed over to azure
  TEST_ASSERT_TRUE(aiInSttCooldown(cds, AI_STT_GROQ, 100050));   // set by run 1
  TEST_ASSERT_FALSE(aiInSttCooldown(cds, AI_STT_GROQ, 110035)); // expires after 10 s
  free(wo); wo = nullptr;

  // phase 2: groq still cooling at the next run's (reset) clock -> azure first
  code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_TRUE(gCalls[0].url.find("stt.speech.microsoft.com") != std::string::npos);
  free(wo); wo = nullptr;

  // phase 3: a groq SUCCESS clears its window (seed an expired-but-slot-busy
  // window; the pipeline's success path resets it to 0)
  AiSttCooldowns cds2 = {};
  cds2.until[AI_STT_GROQ] = 99999;              // expired -> groq eligible again
  cfg.sttCds = &cds2;
  code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_EQUAL_UINT32(0, cds2.until[AI_STT_GROQ]);   // cleared by the success
  free(wo);
}

// The LLM cooldown follows the same policy: a retryable transport refusal SETS
// the session window, and the next successful LLM hit CLEARS it.
void test_llm_cooldown_set_and_cleared_on_success(void) {
  AiCooldowns cds = {};
  AiPipeCfg cfg = baseCfg();
  cfg.llmCds = &cds;
  char u[AI_TEXT_LEN], r[AI_REPLY_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;

  // phase 1: transport refusal -> session window set
  int code = run(M_LLM_TRANSPORT, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_EQUAL_INT(-1, code);
  const uint32_t after = gNow;                  // deterministic mock clock
  TEST_ASSERT_TRUE(aiInCooldown(cds, Provider::GROQ, after + 1));
  TEST_ASSERT_FALSE(aiInCooldown(cds, Provider::GROQ, after + 10001));  // expires

  // phase 2: a successful LLM hit CLEARS the provider's window
  cds.until[(size_t)Provider::GROQ] = 99999;            // expired -> eligible, will be tried
  code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code >= 200 && code < 400);
  TEST_ASSERT_EQUAL_UINT32(0, cds.until[(size_t)Provider::GROQ]);  // cleared on success
  free(wo);
}


void setUp(void) {}
void tearDown(void) {}
// Canary (ROADMAP-hardening B3): the three text buffers the caller passes in,
// from 0 bytes up. Too small fails or clips, but never writes past the cap.
void test_canary_caller_text_buffers(void) {
  const MockMode modes[] = { M_OK, M_STT_NAME_ATLAS, M_LLM_LONG, M_LLM_BODY_TRUNC };
  const size_t caps[] = { 0, 1, 2, 5, 6, 31, 32, 112 };
  for (MockMode m : modes)
    for (size_t uc : caps)
      for (size_t rc : caps) {
        CanaryBuf u(uc), r(rc), t(uc % 8);
        uint8_t* wo = nullptr; uint32_t wl = 0;
        run(m, baseCfg(), u.chars(), uc, r.chars(), rc, &wo, wl, nullptr, t.chars(), t.cap());
        free(wo);
        TEST_ASSERT_TRUE(u.intact());
        TEST_ASSERT_TRUE(r.intact());
        TEST_ASSERT_TRUE(t.intact());
      }
}

// Regression (v1.42.1): a hint longer than AI_TTS_CHARS made the remaining room
// wrap below zero, and the reply copy ran off the end of the speak buffer.
void test_oversized_tts_hint_is_dropped(void) {
  const std::string hint(AI_TTS_CHARS + 50, 'h');
  AiPipeCfg cfg = baseCfg();
  cfg.ttsHint = hint.c_str();
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_OK, cfg, u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code >= 200 && code < 400);         // the hint is dropped, the reply is spoken
  TEST_ASSERT_TRUE(gCalls[2].body.find("hhhh") == std::string::npos);
  TEST_ASSERT_TRUE(gCalls[2].body.find("Paris") != std::string::npos);
  free(wo);
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_pipeline_openai_ok);
  RUN_TEST(test_tts_body_carries_speed_hint_but_reply_is_clean);
  RUN_TEST(test_tts_hint_override_via_cfg);
  RUN_TEST(test_tts_hint_disabled_when_empty);
  RUN_TEST(test_tts_hint_not_applied_to_non_orpheus);
  RUN_TEST(test_pipeline_azure_ok);
  RUN_TEST(test_pipeline_gcp_ok);
  RUN_TEST(test_stt_401_rejected_with_snippet);
  RUN_TEST(test_stt_missing_text_rejected);
  RUN_TEST(test_stt_transcript_overflow_rejected);
  RUN_TEST(test_llm_429_surfaces_code_and_body);
  RUN_TEST(test_llm_long_reply_survives_pipeline);
  RUN_TEST(test_llm_body_truncated_fails_with_sentinel);
  RUN_TEST(test_llm_reply_exact_fill);
  RUN_TEST(test_cfg_default_init_is_safe);
  RUN_TEST(test_tts_provider_fields_unset_still_speaks);
  RUN_TEST(test_tts_transport_failure_no_crash);
  RUN_TEST(test_tts_429_no_double_free);
  RUN_TEST(test_ai_tts_run_speaks_a_chunk);
  RUN_TEST(test_ai_tts_run_rejects_empty_text);
  RUN_TEST(test_tts_short_body_rejected);
  RUN_TEST(test_tts_min_playable_boundary);
  RUN_TEST(test_tts_wav_at_max_cap_accepted);
  RUN_TEST(test_tts_content_anomaly_retries_once);
  RUN_TEST(test_tts_content_anomaly_both_draws_plays_second);
  RUN_TEST(test_tts_normal_content_no_retry);

  RUN_TEST(test_hop_logging_has_per_hop_timings);
  RUN_TEST(test_input_wav_is_uploaded_header_and_all);
  RUN_TEST(test_no_hop_run_when_transport_absent);
  // C1 failover wiring
  RUN_TEST(test_stt_429_fails_over_to_azure);
  RUN_TEST(test_stt_transport_refusal_fails_over_to_azure);
  RUN_TEST(test_stt_all_candidates_refused_returns_transport);
  RUN_TEST(test_llm_transport_surfaces_cleanly);
  RUN_TEST(test_tier_entry_routes_llm_to_its_provider);
  RUN_TEST(test_oracle_free_model_eligible_under_allow_paid_false);
  RUN_TEST(test_paid_llm_model_gated_when_allow_paid_false);
  // C2 spoken-name routing
  RUN_TEST(test_spoken_atlas_routes_question_to_tier);
  RUN_TEST(test_anonymous_question_stays_on_default_tier);
  RUN_TEST(test_spoken_oracle_routes_to_openrouter_free);
  // C3 mid-pipeline failover policy
  RUN_TEST(test_budget_guard_aborts_mid_pipeline);
  RUN_TEST(test_budget_guard_stops_stt_failover);
  RUN_TEST(test_stt_cooldowns_session_scoped_and_cleared_on_success);
  RUN_TEST(test_llm_cooldown_set_and_cleared_on_success);
  RUN_TEST(test_canary_caller_text_buffers);
  RUN_TEST(test_oversized_tts_hint_is_dropped);
  return UNITY_END();
}
