// Host unit tests for src/name_extractor.cpp (Unity, `pio test -e native`).
// note: name_extractor depends on model_registry (alias membership), so both
// .cpp files are compiled in — same as the firmware does.
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include "../../src/model_registry.cpp"
#include "../../src/name_extractor.cpp"

void setUp(void) {}
void tearDown(void) {}

static bool extract(const char* text, char* name, size_t ncap,
                    char* prompt, size_t pcap) {
  return extractName(text, name, ncap, prompt, pcap);
}

void test_leading_alias_with_comma(void) {
  char n[16], p[128];
  TEST_ASSERT_TRUE(extract("atlas, how do I", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("atlas", n);
  TEST_ASSERT_EQUAL_STRING("how do I", p);
}

void test_alias_case_insensitive_canonical(void) {
  char n[16], p[128];
  TEST_ASSERT_TRUE(extract("ATLAS, how do I", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("atlas", n);          // canonical lower-case
  TEST_ASSERT_EQUAL_STRING("how do I", p);

  TEST_ASSERT_TRUE(extract("OrAcLe tell me", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("oracle", n);
  TEST_ASSERT_EQUAL_STRING("tell me", p);
}

void test_alias_without_comma_and_colon(void) {
  char n[16], p[128];
  TEST_ASSERT_TRUE(extract("atlas what is 2+2", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("atlas", n);
  TEST_ASSERT_EQUAL_STRING("what is 2+2", p);

  TEST_ASSERT_TRUE(extract("echo: it's me", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("echo", n);
  TEST_ASSERT_EQUAL_STRING("it's me", p);
}

void test_odd_spacing_around_alias(void) {
  char n[16], p[128];
  TEST_ASSERT_TRUE(extract("  atlas  ,   how do I", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("atlas", n);
  TEST_ASSERT_EQUAL_STRING("how do I", p);
}

void test_plain_question_keeps_full_text(void) {
  char n[16], p[128];
  TEST_ASSERT_FALSE(extract("what is the capital of France?", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("", n);
  TEST_ASSERT_EQUAL_STRING("what is the capital of France?", p);
}

void test_unknown_leading_word_is_not_a_name(void) {
  char n[16], p[128];
  TEST_ASSERT_FALSE(extract("banana split please", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("", n);
  TEST_ASSERT_EQUAL_STRING("banana split please", p);
}

void test_empty_and_null_text(void) {
  char n[16], p[128];
  TEST_ASSERT_FALSE(extract("", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("", n);
  TEST_ASSERT_FALSE(extract(NULL, n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("", n);
}

void test_prompt_only_after_alias(void) {
  char n[16], p[128];
  // an alias with nothing after it -> empty prompt but a valid name
  TEST_ASSERT_TRUE(extract("atlas", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("atlas", n);
  TEST_ASSERT_EQUAL_STRING("", p);
}

void test_small_buffers_are_clamped(void) {
  char n[4], p[8];
  TEST_ASSERT_TRUE(extract("atlas, hello world", n, sizeof(n), p, sizeof(p)));
  TEST_ASSERT_EQUAL_STRING("atl", n);     // name clamps to cap-1
  TEST_ASSERT_EQUAL_STRING("hello w", p); // prompt clamps too, still NUL-terminated
}

// Canary (ROADMAP-hardening B3), both the routed and the whole-text path.
// Regression (v1.42.1): the initial clear wrote a NUL even into a 0-byte buffer.
void test_canary_all_caps(void) {
  const char* texts[] = { "atlas, hello", "what is 2+2?", "   ", "", "averyveryverylongfirstword x" };
  for (const char* text : texts)
    for (size_t nc = 0; nc <= 8; nc++)
      for (size_t pc = 0; pc <= 32; pc++) {
        CanaryBuf n(nc), p(pc);
        extractName(text, n.chars(), nc, p.chars(), pc);
        TEST_ASSERT_TRUE(n.intact());
        TEST_ASSERT_TRUE(p.intact());
        TEST_ASSERT_TRUE(nc == 0 || n.terminated());
        TEST_ASSERT_TRUE(pc == 0 || p.terminated());
      }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_leading_alias_with_comma);
  RUN_TEST(test_alias_case_insensitive_canonical);
  RUN_TEST(test_alias_without_comma_and_colon);
  RUN_TEST(test_odd_spacing_around_alias);
  RUN_TEST(test_plain_question_keeps_full_text);
  RUN_TEST(test_unknown_leading_word_is_not_a_name);
  RUN_TEST(test_empty_and_null_text);
  RUN_TEST(test_prompt_only_after_alias);
  RUN_TEST(test_small_buffers_are_clamped);
  RUN_TEST(test_canary_all_caps);
  return UNITY_END();
}