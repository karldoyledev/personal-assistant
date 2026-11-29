// Host unit tests for src/ai_pipe.cpp (Unity, `pio test -e native`) using a
// MOCK clock + MOCK HTTP responder. This exercises the REAL pipeline code
// (body building, provider dispatch, JSON parsing, hop timing, WAV-length
// guard and the hop logging) with NO hardware and NO network.
//
// Builds exactly like the other host suites: the test .cpp #includes the pure
// module sources directly (api.cpp / wav.cpp / ai_pipe.cpp).
#include <unity.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "../../src/api.cpp"
#include "../../src/wav.cpp"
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
  M_LLM_429,     // LLM 429 {"error":"rate limited"}
  M_TTS_SHORT,   // TTS 200 with a body below the minimum playable length
};
static MockMode gMode = M_OK;
struct Call { std::string url; size_t bodyLen; };
static std::vector<Call> gCalls;

static uint8_t* clone(const char* s, uint32_t* lenOut) {
  const size_t n = strlen(s) + 1;              // include NUL so parsers are happy
  uint8_t* p = (uint8_t*)malloc(n);
  memcpy(p, s, n);
  *lenOut = (uint32_t)n;
  return p;
}

static int mockRequest(const char* url, uint32_t bodyLen, uint32_t cap,
                       uint8_t** out, uint32_t& outLen) {
  *out = nullptr; outLen = 0;
  gCalls.push_back({ std::string(url ? url : ""), (size_t)bodyLen });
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
    if (gMode == M_LLM_429) { *out = clone("{\"error\":\"rate limited\"}", &n); outLen = n; return 429; }
    *out = clone("{\"choices\":[{\"message\":{\"role\":\"assistant\","
                 "\"content\":\"The capital of France is Paris.\"}}]}", &n);
    outLen = n;
    return 200;
  }
  if (isTts) {
    if (gMode == M_TTS_SHORT) {                      // below kWavHeaderSize+16 -> rejected
      *out = (uint8_t*)malloc(40);
      memset(*out, 0, 40);
      outLen = 40;
      return 200;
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
  (void)body; (void)ctype; (void)authKey;
  return mockRequest(url, bodyLen, cap, out, outLen);
}

static int mockPostHdr(const char* url, const uint8_t* body, uint32_t bodyLen, const char* ctype,
                       const char* hdrName, const char* hdrValue, uint32_t cap,
                       uint8_t** out, uint32_t& outLen) {
  (void)body; (void)ctype; (void)hdrName; (void)hdrValue;
  return mockRequest(url, bodyLen, cap, out, outLen);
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
  c.aiKey     = "gsk_TEST";
  c.sttModel  = "whisper-large-v3-turbo";
  c.chatModel = "openai/gpt-oss-20b";
  c.ttsModel  = "canopylabs/orpheus-v1-english";
  c.ttsVoice  = "troy";
  c.sysPrompt = "You are a friendly assistant.";
  c.azureKey  = "AZURE_SPEECH_KEY";
  return c;
}

static void makeWav(uint8_t* buf, uint32_t* len) {
  const uint32_t dat = 3200;
  memset(buf, 0, kWavHeaderSize + dat);
  wavBuildHeader(buf, 16000, 1, 16, dat);
  *len = kWavHeaderSize + dat;
}

// Runs the REAL pipeline against the mock transport; returns the HTTP/code.
static int run(MockMode mode, AiPipeCfg cfg,
               char* user, size_t ucap, char* reply, size_t rcap,
               uint8_t** wavOut, uint32_t& wavLen) {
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
                             user, ucap, reply, rcap, wavOut, wavLen);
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
  TEST_ASSERT_TRUE(logHas("pipeline ok in"));
  TEST_ASSERT_TRUE(logHas("pipeline ok in 49 ms (stt +7, llm +7, tts +7)"));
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

void test_tts_short_body_rejected(void) {
  char u[AI_TEXT_LEN], r[AI_TEXT_LEN];
  uint8_t* wo = nullptr; uint32_t wl = 0;
  const int code = run(M_TTS_SHORT, baseCfg(), u, sizeof(u), r, sizeof(r), &wo, wl);

  TEST_ASSERT_EQUAL_INT(-943, code);
  TEST_ASSERT_NULL(wo);
  TEST_ASSERT_TRUE(logHas("TTS failed: code 200"));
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
  TEST_ASSERT_TRUE(logHas("pipeline ok in 49 ms (stt +7, llm +7, tts +7)"));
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
                             wavbuf, wavLenIn, u, sizeof(u), r, sizeof(r), &wo, wl);
  TEST_ASSERT_TRUE(code < 0);                       // no crash, clean negative code
}

// Unity expects setUp/tearDown to be defined when running custom-main suites
// (the lib's non-stub build references them strongly). Empty is correct: this
// suite keeps all state in file-scope globals that each `run()` call resets.
void setUp(void) {}
void tearDown(void) {}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_pipeline_openai_ok);
  RUN_TEST(test_pipeline_azure_ok);
  RUN_TEST(test_pipeline_gcp_ok);
  RUN_TEST(test_stt_401_rejected_with_snippet);
  RUN_TEST(test_stt_missing_text_rejected);
  RUN_TEST(test_llm_429_surfaces_code_and_body);
  RUN_TEST(test_tts_short_body_rejected);
  RUN_TEST(test_hop_logging_has_per_hop_timings);
  RUN_TEST(test_input_wav_is_uploaded_header_and_all);
  RUN_TEST(test_no_hop_run_when_transport_absent);
  return UNITY_END();
}
