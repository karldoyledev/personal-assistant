// Host unit tests for src/ai_client.cpp (Unity, `pio test -e native`).
// Proves the multi-provider adapter layers over src/api WITHOUT rebuilding the
// wire formats: every body produced via ai_client equals a direct api call.
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include <cstdio>
#include "../../src/model_registry.cpp"
#include "../../src/api.cpp"
#include "../../src/ai_client.cpp"

void setUp(void) {}
void tearDown(void) {}

// ---------------------------------------------------------------------------
// response classification (ROADMAP-voice failover classes)
// ---------------------------------------------------------------------------

void test_classify_success(void) {
  TEST_ASSERT_EQUAL(AI_RES_OK, aiClassify(200));
  TEST_ASSERT_EQUAL(AI_RES_OK, aiClassify(204));
  TEST_ASSERT_EQUAL(AI_RES_OK, aiClassify(302));   // redirect handled upstream
}

void test_classify_retryable(void) {
  TEST_ASSERT_EQUAL(AI_RES_RETRYABLE, aiClassify(429));
  TEST_ASSERT_EQUAL(AI_RES_RETRYABLE, aiClassify(500));
  TEST_ASSERT_EQUAL(AI_RES_RETRYABLE, aiClassify(503));
  TEST_ASSERT_TRUE(aiResultRetryable(AI_RES_RETRYABLE));
}

void test_classify_misconfig_and_abort(void) {
  TEST_ASSERT_EQUAL(AI_RES_MISCONFIG, aiClassify(401));
  TEST_ASSERT_EQUAL(AI_RES_MISCONFIG, aiClassify(403));
  TEST_ASSERT_EQUAL(AI_RES_MISCONFIG, aiClassify(404));
  TEST_ASSERT_EQUAL(AI_RES_TEXT_ERROR, aiClassify(400));
  TEST_ASSERT_EQUAL(AI_RES_TEXT_ERROR, aiClassify(413));
  TEST_ASSERT_FALSE(aiResultRetryable(AI_RES_TEXT_ERROR));   // abort, no fallback
}

void test_classify_transport(void) {
  TEST_ASSERT_EQUAL(AI_RES_TRANSPORT, aiClassify(0));    // timeout / offline
  TEST_ASSERT_EQUAL(AI_RES_TRANSPORT, aiClassify(-1));   // HTTPC_ERROR_CONNECTION_REFUSED
                                                        // (live Groq refusal, 2026-11-29)
  TEST_ASSERT_EQUAL(AI_RES_TRANSPORT, aiClassify(-21));
  TEST_ASSERT_TRUE(aiResultRetryable(AI_RES_TRANSPORT));
  TEST_ASSERT_EQUAL_STRING("transport", aiResultName(AI_RES_TRANSPORT));
}

// ---------------------------------------------------------------------------
// step names + model routing
// ---------------------------------------------------------------------------

void test_step_names_and_paths(void) {
  TEST_ASSERT_EQUAL_STRING("STT", aiStepName(AI_STEP_STT));
  TEST_ASSERT_EQUAL_STRING("LLM", aiStepName(AI_STEP_LLM));
  TEST_ASSERT_EQUAL_STRING("TTS", aiStepName(AI_STEP_TTS));
  TEST_ASSERT_EQUAL_STRING("/audio/transcriptions", aiStepPath(AI_STEP_STT));
  TEST_ASSERT_EQUAL_STRING("/chat/completions", aiStepPath(AI_STEP_LLM));
  TEST_ASSERT_EQUAL_STRING("/audio/speech", aiStepPath(AI_STEP_TTS));
}

void test_step_model_and_voice_routing(void) {
  ModelEntry atlas = modelByName("atlas");
  TEST_ASSERT_EQUAL_STRING("whisper-large-v3-turbo", aiStepModel(atlas, AI_STEP_STT));
  TEST_ASSERT_EQUAL_STRING("openai/gpt-oss-120b", aiStepModel(atlas, AI_STEP_LLM));
  TEST_ASSERT_EQUAL_STRING("canopylabs/orpheus-v1-english", aiStepModel(atlas, AI_STEP_TTS));
  TEST_ASSERT_EQUAL_STRING("troy", aiStepVoice(atlas, AI_STEP_TTS));
  TEST_ASSERT_EQUAL_STRING("", aiStepVoice(atlas, AI_STEP_LLM));   // voice is TTS-only
}
// ---------------------------------------------------------------------------
// endpoint planning
// ---------------------------------------------------------------------------

void test_endpoint_groq_all_steps(void) {
  ModelEntry echo = modelByName("echo");
  AiEndpoint ep;
  TEST_ASSERT_TRUE(aiEndpointFor(echo, AI_STEP_LLM, "", "", ep));
  TEST_ASSERT_EQUAL_STRING("https://api.groq.com/openai/v1", ep.base);
  TEST_ASSERT_EQUAL_STRING("https://api.groq.com/openai/v1/chat/completions", ep.url);
  TEST_ASSERT_TRUE(aiEndpointFor(echo, AI_STEP_STT, "", "", ep));
  TEST_ASSERT_EQUAL_STRING("https://api.groq.com/openai/v1/audio/transcriptions", ep.url);
  TEST_ASSERT_TRUE(aiEndpointFor(echo, AI_STEP_TTS, "", "", ep));
  TEST_ASSERT_EQUAL_STRING("https://api.groq.com/openai/v1/audio/speech", ep.url);
}

void test_endpoint_oracle_llm_openrouter(void) {
  ModelEntry oracle = modelByName("oracle");
  AiEndpoint ep;
  // LLM step uses the entry's provider (OpenRouter) without an override.
  TEST_ASSERT_TRUE(aiEndpointFor(oracle, AI_STEP_LLM, "", "", ep));
  TEST_ASSERT_EQUAL_STRING("https://openrouter.ai/api/v1", ep.base);
  TEST_ASSERT_EQUAL_STRING("https://openrouter.ai/api/v1/chat/completions", ep.url);
}

void test_endpoint_step_override_base_and_key(void) {
  // §5.2: every tier's STT/TTS primary runs on Groq even when LLM is OpenRouter
  ModelEntry oracle = modelByName("oracle");
  AiEndpoint ep;
  const char* groqKey = "gsk_TEST";
  TEST_ASSERT_TRUE(aiEndpointFor(oracle, AI_STEP_STT, "https://api.groq.com/openai/v1", groqKey, ep));
  TEST_ASSERT_EQUAL_STRING("https://api.groq.com/openai/v1/audio/transcriptions", ep.url);
  TEST_ASSERT_EQUAL_STRING("gsk_TEST", ep.key);
}

void test_endpoint_rejects_bad_input(void) {
  ModelEntry echo = modelByName("echo");
  AiEndpoint ep;
  // a bad step -> empty path -> clean failure, never UB
  TEST_ASSERT_FALSE(aiEndpointFor(echo, (AiStep)99, "", "", ep));
}

// ---------------------------------------------------------------------------
// no duplicated wire format: ai_client output == direct api call output
// ---------------------------------------------------------------------------

static bool contains(const char* hay, const char* needle) {
  return strstr(hay, needle) != NULL;
}

void test_chat_body_delegates_to_api_builder(void) {
  ModelEntry atlas = modelByName("atlas");
  char via[1024], direct[1024];
  size_t a = 0, b = 0;
  TEST_ASSERT_TRUE(aiBuildChatBody(atlas, "Be brief.", "Hello", via, sizeof(via), a));
  TEST_ASSERT_TRUE(apiBuildChat(direct, sizeof(direct), b, atlas.llm, "Be brief.", "Hello"));
  TEST_ASSERT_EQUAL(a, b);
  TEST_ASSERT_EQUAL_STRING(via, direct);               // identical bytes
  TEST_ASSERT_TRUE(contains(via, "\"model\":\"openai/gpt-oss-120b\""));
}

void test_tts_body_delegates_to_api_builder(void) {
  ModelEntry echo = modelByName("echo");
  char via[1024], direct[1024];
  size_t a = 0, b = 0;
  TEST_ASSERT_TRUE(aiBuildTtsBody(echo, "Hello there", via, sizeof(via), a));
  TEST_ASSERT_TRUE(apiBuildTts(direct, sizeof(direct), b, echo.tts, echo.voice, "Hello there"));
  TEST_ASSERT_EQUAL(a, b);
  TEST_ASSERT_EQUAL_STRING(via, direct);
  TEST_ASSERT_FALSE(contains(via, "sample_rate"));   // (v1.40.0) Groq only relabels the header
}

void test_stt_layout_delegates_to_api_builder(void) {
  ModelEntry echo = modelByName("echo");
  uint8_t wav[4] = { 'W', 'A', 'V', 'X' };
  ApiSttLayout via, direct;
  TEST_ASSERT_TRUE(aiSttLayoutFor(echo, "----BOUND", sizeof(wav), via));
  TEST_ASSERT_TRUE(apiSttLayout("----BOUND", sizeof(wav), echo.stt, direct));
  TEST_ASSERT_EQUAL(via.headLen, direct.headLen);
  TEST_ASSERT_EQUAL(via.totalLen, direct.totalLen);
}
// ---------------------------------------------------------------------------
// failover loop (ROADMAP-voice §5): priority + eligibility gates
// ---------------------------------------------------------------------------

void test_next_eligible_skips_gated(void) {
  AiCandidate chain[3] = {
    { Provider::GROQ,       /*hasKey*/ true,  /*cd*/ false, /*paid*/ false },
    { Provider::OPENROUTER, /*hasKey*/ true,  /*cd*/ false, /*paid*/ true },
    { Provider::GEMINI,     /*hasKey*/ false, /*cd*/ false, /*paid*/ false },
  };
  // free-first (allowPaid=false): groq, then nothing eligible
  TEST_ASSERT_EQUAL(0, aiNextEligible(chain, 3, false, -1));
  TEST_ASSERT_EQUAL(-1, aiNextEligible(chain, 3, false, 0));
  // paid allowed: openrouter is next
  TEST_ASSERT_EQUAL(1, aiNextEligible(chain, 3, true, 0));
  // gemini skipped entirely (no key) even last
  TEST_ASSERT_EQUAL(-1, aiNextEligible(chain, 3, true, 1));
}

void test_next_eligible_skips_cooldown(void) {
  AiCandidate chain[2] = {
    { Provider::GROQ,       true,  /*cd*/ true,  false },
    { Provider::OPENROUTER, true,  /*cd*/ false, false },
  };
  TEST_ASSERT_EQUAL(1, aiNextEligible(chain, 2, false, -1));   // groq cooling down
  TEST_ASSERT_EQUAL(-1, aiNextEligible(chain, 2, false, 1));
  TEST_ASSERT_EQUAL(-1, aiNextEligible(NULL, 2, false, -1));
  TEST_ASSERT_EQUAL(-1, aiNextEligible(chain, 0, false, -1));
}

void test_cooldown_windows(void) {
  AiCooldowns c = {};
  const uint32_t now = 100000;
  TEST_ASSERT_FALSE(aiInCooldown(c, Provider::GROQ, now));
  aiNoteFailure(c, Provider::GROQ, now, 5000);
  TEST_ASSERT_TRUE(aiInCooldown(c, Provider::GROQ, now + 1000));
  TEST_ASSERT_FALSE(aiInCooldown(c, Provider::GROQ, now + 5000));   // expires
  aiNoteFailure(c, Provider::GROQ, now, 30000);
  aiClearCooldown(c, Provider::GROQ);
  TEST_ASSERT_FALSE(aiInCooldown(c, Provider::GROQ, now + 1));      // cleared
  // out-of-range provider index is safely ignored
  aiNoteFailure(c, (Provider)77, now, 1000);
  TEST_ASSERT_FALSE(aiInCooldown(c, (Provider)77, now + 1));
}

// ---------------------------------------------------------------------------
// C1: STT adapter chain + paid policy (ai-chain.json / ROADMAP-voice §5)
// ---------------------------------------------------------------------------

void test_stt_kind_names(void) {
  TEST_ASSERT_EQUAL_STRING("groq", aiSttKindName(AI_STT_GROQ));
  TEST_ASSERT_EQUAL_STRING("azure", aiSttKindName(AI_STT_AZURE));
  TEST_ASSERT_EQUAL_STRING("gcp", aiSttKindName(AI_STT_GCP));
}

void test_stt_chain_eligibility(void) {
  AiSttCandidate chain[3] = {
    { AI_STT_GROQ,  /*hasKey*/ true,  /*cd*/ false, /*paid*/ false },
    { AI_STT_AZURE, /*hasKey*/ true,  /*cd*/ false, /*paid*/ false },
    { AI_STT_GCP,   /*hasKey*/ false, /*cd*/ false, /*paid*/ false },   // no gcp key
  };
  TEST_ASSERT_EQUAL(0, aiNextSttEligible(chain, 3, false, -1));
  TEST_ASSERT_EQUAL(1, aiNextSttEligible(chain, 3, false, 0));
  TEST_ASSERT_EQUAL(-1, aiNextSttEligible(chain, 3, false, 1));   // gcp skipped (no key)
  TEST_ASSERT_EQUAL(-1, aiNextSttEligible(NULL, 1, false, -1));
  TEST_ASSERT_EQUAL(-1, aiNextSttEligible(chain, 0, false, -1));
}

void test_stt_chain_skips_cooldown_and_paid(void) {
  AiSttCandidate chain[3] = {
    { AI_STT_GROQ,  true, /*cd*/ true,  false },   // cooling down -> skipped
    { AI_STT_AZURE, true, /*cd*/ false, false },
    { AI_STT_GCP,   true, /*cd*/ false, /*paid*/ true },   // paid, gated
  };
  TEST_ASSERT_EQUAL(1, aiNextSttEligible(chain, 3, false, -1));   // azure only
  TEST_ASSERT_EQUAL(-1, aiNextSttEligible(chain, 3, false, 1));
  TEST_ASSERT_EQUAL(2, aiNextSttEligible(chain, 3, true, 1));    // allowPaid opens gcp
}

void test_stt_cooldown_windows(void) {
  AiSttCooldowns c = {};
  const uint32_t now = 5000;
  TEST_ASSERT_FALSE(aiInSttCooldown(c, AI_STT_GROQ, now));
  aiNoteSttFailure(c, AI_STT_GROQ, now, 10000);
  TEST_ASSERT_TRUE(aiInSttCooldown(c, AI_STT_GROQ, now + 9999));
  TEST_ASSERT_FALSE(aiInSttCooldown(c, AI_STT_GROQ, now + 10000));   // expires
  // C3 cooldown reset timing: a success clears the window immediately (no stale
  // backoff) — and an out-of-range kind is safely ignored.
  aiNoteSttFailure(c, AI_STT_AZURE, now, 30000);
  aiClearSttCooldown(c, AI_STT_AZURE);
  TEST_ASSERT_FALSE(aiInSttCooldown(c, AI_STT_AZURE, now + 1));
  aiNoteSttFailure(c, (AiSttKind)77, now, 1000);    // out-of-range ignored
  TEST_ASSERT_FALSE(aiInSttCooldown(c, (AiSttKind)77, now + 1));
  aiClearSttCooldown(c, (AiSttKind)77);             // out-of-range clear ignored
  TEST_ASSERT_FALSE(aiInSttCooldown(c, (AiSttKind)77, now + 1));
}

void test_provider_paid_policy(void) {
  TEST_ASSERT_FALSE(aiProviderPaid(Provider::GROQ));
  TEST_ASSERT_TRUE(aiProviderPaid(Provider::OPENROUTER));   // per-use paid by policy
  TEST_ASSERT_FALSE(aiProviderPaid(Provider::GEMINI));
  // The oracle tier's `:free` models are free DESPITE the openrouter default:
  // aiModelFree() is the model-level override the C1 gate uses.
  TEST_ASSERT_TRUE(aiModelFree("nvidia/nemotron-3-ultra-550b-a55b:free"));
  TEST_ASSERT_TRUE(aiModelFree("x:free"));
  TEST_ASSERT_FALSE(aiModelFree("deepseek/deepseek-v4-flash"));
  TEST_ASSERT_FALSE(aiModelFree(nullptr));
  TEST_ASSERT_FALSE(aiModelFree("openai/gpt-oss-20b"));
}

// Canary (ROADMAP-hardening B3): oversized base/key are cut or refused inside
// the AiEndpoint's fixed arrays.
void test_canary_endpoint_oversized_inputs(void) {
  for (size_t bl = 1; bl <= AI_CLIENT_URL_LEN + 8; bl++) {
    const std::string base(bl, 'b');
    const std::string key(AI_CLIENT_KEY_LEN - 4 + bl % 8, 'k');       // around the exact fit
    CanaryBuf b(sizeof(AiEndpoint));
    AiEndpoint* ep = new (b.bytes()) AiEndpoint;
    const bool ok = aiEndpointFor(modelDefault(), AI_STEP_STT, base.c_str(), key.c_str(), *ep);
    TEST_ASSERT_TRUE(b.intact());
    TEST_ASSERT_NOT_NULL(memchr(ep->base, 0, sizeof(ep->base)));
    if (!ok) continue;
    TEST_ASSERT_NOT_NULL(memchr(ep->url, 0, sizeof(ep->url)));
    TEST_ASSERT_NOT_NULL(memchr(ep->key, 0, sizeof(ep->key)));
  }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_classify_success);
  RUN_TEST(test_classify_retryable);
  RUN_TEST(test_classify_misconfig_and_abort);
  RUN_TEST(test_classify_transport);
  RUN_TEST(test_step_names_and_paths);
  RUN_TEST(test_step_model_and_voice_routing);
  RUN_TEST(test_endpoint_groq_all_steps);
  RUN_TEST(test_endpoint_oracle_llm_openrouter);
  RUN_TEST(test_endpoint_step_override_base_and_key);
  RUN_TEST(test_endpoint_rejects_bad_input);
  RUN_TEST(test_chat_body_delegates_to_api_builder);
  RUN_TEST(test_tts_body_delegates_to_api_builder);
  RUN_TEST(test_stt_layout_delegates_to_api_builder);
  RUN_TEST(test_next_eligible_skips_gated);
  RUN_TEST(test_next_eligible_skips_cooldown);
  RUN_TEST(test_cooldown_windows);
  // C1: STT adapter chain + paid policy
  RUN_TEST(test_stt_kind_names);
  RUN_TEST(test_stt_chain_eligibility);
  RUN_TEST(test_stt_chain_skips_cooldown_and_paid);
  RUN_TEST(test_stt_cooldown_windows);
  RUN_TEST(test_provider_paid_policy);
  RUN_TEST(test_canary_endpoint_oversized_inputs);
  return UNITY_END();
}