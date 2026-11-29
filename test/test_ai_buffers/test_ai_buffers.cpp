// Host suite for src/ai_buffers.h — the AI pipeline's tuning surface.
//
// The static_asserts inside the header already refuse impossible settings at
// compile time on EVERY build (device + host), so a tuning change that breaks
// the chain simply won't compile. These tests re-verify the arithmetic at run
// time and PRINT the configured values so a tuning change is visible in the
// test log (and `test_tuning_report` mirrors the device's `buffers` command).
#include <unity.h>
#include <cstdio>
#include "../../src/ai_buffers.h"

void setUp(void) {}
void tearDown(void) {}

void test_text_chain_invariants(void) {
  // What you ask (STT) stays tiny; the answer can only be >= the question.
  TEST_ASSERT_TRUE(AI_TEXT_LEN > 0);
  TEST_ASSERT_TRUE(AI_REPLY_LEN >= AI_TEXT_LEN);
  // The body must always be able to carry the reply, escaped up to 2x, plus
  // JSON framing ("choices"/"message"/"content"/"usage").
  TEST_ASSERT_TRUE(AI_JSON_CAP >= (AI_REPLY_LEN * 2) + 1024);
}

void test_spoken_chain_invariants(void) {
  // You can't speak more than has been written.
  TEST_ASSERT_TRUE(AI_TTS_CHARS > 0 && AI_TTS_CHARS <= AI_REPLY_LEN);
  // The voice output cap must be large enough for a real WAV...
  TEST_ASSERT_TRUE(AI_TTS_WAV_CAP >= 64 * 1024UL);
  // ...and it really is a seconds budget: the WAV must hold at least 1 s.
  TEST_ASSERT_TRUE(AI_TTS_WAV_CAP / 32000UL >= 1);
}

// Prints exactly what the device's `buffers` command reports, so a tuning
// change shows up in the CI/log output as well as on the board.
void test_tuning_report(void) {
  printf("AI tuning: STT %u chars | written reply %u chars | LLM body %u B | "
         "spoken %u chars | TTS WAV %u B (~%lu s)\n",
         (unsigned)AI_TEXT_LEN, (unsigned)AI_REPLY_LEN, (unsigned)AI_JSON_CAP,
         (unsigned)AI_TTS_CHARS, (unsigned)AI_TTS_WAV_CAP,
         (unsigned long)(AI_TTS_WAV_CAP / 32000UL));
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_text_chain_invariants);
  RUN_TEST(test_spoken_chain_invariants);
  RUN_TEST(test_tuning_report);
  return UNITY_END();
}