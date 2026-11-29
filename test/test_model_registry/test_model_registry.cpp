// Host unit tests for src/model_registry.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <cstring>
#include "../../src/model_registry.cpp"

void setUp(void) {}
void tearDown(void) {}

// ---------------------------------------------------------------------------
// default resolution: unknown / empty -> LOW (echo)
// ---------------------------------------------------------------------------

void test_default_on_null_and_empty(void) {
  ModelEntry e = modelByName(NULL);
  TEST_ASSERT_EQUAL_STRING("echo", e.name);
  TEST_ASSERT_EQUAL(Tier::TIER_LOW, e.tier);
  TEST_ASSERT_EQUAL(Provider::GROQ, e.provider);

  e = modelByName("");
  TEST_ASSERT_EQUAL_STRING("echo", e.name);
  TEST_ASSERT_EQUAL(Tier::TIER_LOW, e.tier);

  e = modelDefault();
  TEST_ASSERT_EQUAL_STRING("echo", e.name);
  TEST_ASSERT_EQUAL(Tier::TIER_LOW, e.tier);
}

void test_unknown_name_falls_back_to_low(void) {
  ModelEntry e = modelByName("no-such-model");
  TEST_ASSERT_EQUAL_STRING("echo", e.name);
  TEST_ASSERT_EQUAL(Tier::TIER_LOW, e.tier);
}

// ---------------------------------------------------------------------------
// case-insensitive lookups
// ---------------------------------------------------------------------------

void test_lookup_case_insensitive(void) {
  ModelEntry e = modelByName("ATLAS");
  TEST_ASSERT_EQUAL_STRING("atlas", e.name);
  TEST_ASSERT_EQUAL(Tier::TIER_MEDIUM, e.tier);
  TEST_ASSERT_EQUAL_STRING("openai/gpt-oss-120b", e.llm);

  e = modelByName("OrAcLe");
  TEST_ASSERT_EQUAL_STRING("oracle", e.name);
  TEST_ASSERT_EQUAL(Tier::TIER_HARD, e.tier);
  TEST_ASSERT_EQUAL(Provider::OPENROUTER, e.provider);
}

void test_echo_entry_fields(void) {
  ModelEntry e = modelByName("echo");
  TEST_ASSERT_EQUAL(Provider::GROQ, e.provider);
  TEST_ASSERT_EQUAL_STRING("openai/gpt-oss-20b", e.llm);
  TEST_ASSERT_EQUAL_STRING("whisper-large-v3-turbo", e.stt);
  TEST_ASSERT_EQUAL_STRING("canopylabs/orpheus-v1-english", e.tts);
  TEST_ASSERT_EQUAL_STRING("troy", e.voice);
}

void test_oracle_llm_is_openrouter_free(void) {
  ModelEntry e = modelByName("oracle");
  TEST_ASSERT_EQUAL(Provider::OPENROUTER, e.provider);
  // primary of the HARD `:free` rotation (rotation itself lives in ai-chain.json)
  TEST_ASSERT_EQUAL_STRING("nvidia/nemotron-3-ultra-550b-a55b:free", e.llm);
}

// ---------------------------------------------------------------------------
// known-name membership (name_extractor depends on this)
// ---------------------------------------------------------------------------

void test_known_names(void) {
  TEST_ASSERT_TRUE(modelIsKnown("echo"));
  TEST_ASSERT_TRUE(modelIsKnown("ATLAS"));
  TEST_ASSERT_TRUE(modelIsKnown("oracle"));
  TEST_ASSERT_FALSE(modelIsKnown(""));
  TEST_ASSERT_FALSE(modelIsKnown(NULL));
  TEST_ASSERT_FALSE(modelIsKnown("what"));
  TEST_ASSERT_FALSE(modelIsKnown("banana"));
}

// ---------------------------------------------------------------------------
// labels + provider defaults
// ---------------------------------------------------------------------------

void test_labels(void) {
  TEST_ASSERT_EQUAL_STRING("LOW", tierName(Tier::TIER_LOW));
  TEST_ASSERT_EQUAL_STRING("MEDIUM", tierName(Tier::TIER_MEDIUM));
  TEST_ASSERT_EQUAL_STRING("HARD", tierName(Tier::TIER_HARD));
  TEST_ASSERT_EQUAL_STRING("groq", providerName(Provider::GROQ));
  TEST_ASSERT_EQUAL_STRING("openrouter", providerName(Provider::OPENROUTER));
  TEST_ASSERT_EQUAL_STRING("gemini", providerName(Provider::GEMINI));
}

void test_provider_base_urls(void) {
  TEST_ASSERT_EQUAL_STRING("https://api.groq.com/openai/v1",
                           providerBaseUrl(Provider::GROQ));
  TEST_ASSERT_EQUAL_STRING("https://openrouter.ai/api/v1",
                           providerBaseUrl(Provider::OPENROUTER));
  TEST_ASSERT_EQUAL_STRING("https://generativelanguage.googleapis.com/v1beta/openai/",
                           providerBaseUrl(Provider::GEMINI));
}

// providerApiKey comes from git-ignored src/secrets.h (may be "" on the host).
void test_provider_api_key_source(void) {
  // never crashes and always returns *something* (the empty placeholder on host)
  TEST_ASSERT_NOT_NULL(providerApiKey(Provider::GROQ));
  TEST_ASSERT_NOT_NULL(providerApiKey(Provider::OPENROUTER));
  TEST_ASSERT_NOT_NULL(providerApiKey(Provider::GEMINI));
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_default_on_null_and_empty);
  RUN_TEST(test_unknown_name_falls_back_to_low);
  RUN_TEST(test_lookup_case_insensitive);
  RUN_TEST(test_echo_entry_fields);
  RUN_TEST(test_oracle_llm_is_openrouter_free);
  RUN_TEST(test_known_names);
  RUN_TEST(test_labels);
  RUN_TEST(test_provider_base_urls);
  RUN_TEST(test_provider_api_key_source);
  return UNITY_END();
}