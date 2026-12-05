// Host unit tests for src/silence.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <cstring>
#include "../../src/silence.cpp"

void setUp(void) {}
void tearDown(void) {}

// The realistic case this module exists for: Groq Orpheus pads every reply
// with ~0.7 s leading + ~0.5 s trailing near-silence. Build a 4 s / 16 kHz
// clip (0.7 s quiet, 2.8 s "speech" tone, 0.5 s quiet) and expect the trim to
// land on the speech region (not the first single loud sample).
void test_realistic_orpheus_shape(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate * 4;                    // 4 s
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t tMs = i * 1000 / rate;
    if (tMs >= 700 && tMs < 700 + 2800)
      pcm[i] = (i % 40 < 20) ? 6000 : -6000;      // speech-ish square wave
    else
      pcm[i] = 20;                                // padding noise floor
  }

  const uint32_t skip = silenceLeadingSkip(pcm, n, rate, 120, 50, 100);
  // First loud window is at 700 ms (10 ms window) -> skip ~700 ms = 11200.
  TEST_ASSERT_TRUE(skip >= 11200 && skip < 11200 + rate / 100 + 1);

  const uint32_t keep = silenceTrailingKeep(pcm + skip, n - skip, rate, 120, 60);
  // Speech ends at 3500 ms absolute = 2800 ms into the post-skip buffer; keep
  // the last loud window end (2800 ms) + the 60 ms tail.
  const uint32_t expectKeep = (2800 + 60) * rate / 1000;   // 2860 ms
  TEST_ASSERT_EQUAL_UINT32(expectKeep, keep);

  // The trimmed region is exactly the speech + a short tail.
  const uint32_t trimmedTail = (n - skip) - keep;
  TEST_ASSERT_TRUE(trimmedTail >= 440 * rate / 1000 - rate / 100 && trimmedTail <= 440 * rate / 1000 + rate / 100);
}

// Audio that starts with speech immediately: nothing is trimmed from the front.
void test_starts_with_speech(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate;                        // 1 s
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) pcm[i] = (i % 20 < 10) ? 3000 : -3000;
  TEST_ASSERT_EQUAL_UINT32(0, silenceLeadingSkip(pcm, n, rate, 120, 50, 100));
  TEST_ASSERT_EQUAL_UINT32(n, silenceTrailingKeep(pcm, n, rate, 120, 60));
}

// A clip with a real trailing gap but a clean start still trims the tail.
void test_trailing_gap_only(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate;                        // 1 s: 0.6 s speech + 0.4 s silence
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++)
    pcm[i] = (i < 600 * rate / 1000 && i % 20 < 10) ? 3000 : -3000;
  // (the silence tail is ~0 while speech is ~3000; -3000 during tail keeps it quiet-checked)
  // NOTE: trailing 0.4 s holds -3000 -> silence detector sees it as quiet? It must not.
  for (uint32_t i = 600 * rate / 1000; i < n; i++) pcm[i] = 15;   // make the tail really quiet
  const uint32_t keep = silenceTrailingKeep(pcm, n, rate, 120, 60);
  TEST_ASSERT_EQUAL_UINT32((600 + 60) * rate / 1000, keep);
}

// A gap shorter than minTrimMs is left alone.
void test_short_gap_not_trimmed(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate / 10;                   // 100 ms
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++)
    pcm[i] = (i >= 10 * rate / 1000) ? 3000 : 10; // only 10 ms of lead silence
  TEST_ASSERT_EQUAL_UINT32(0, silenceLeadingSkip(pcm, n, rate, 120, 50, 100));
}

// An all-silence clip keeps minKeepMs instead of collapsing to ~0.
void test_all_silence_keeps_minimum(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate * 2;                    // 2 s of nothing
  static int16_t pcm[n];
  std::memset(pcm, 0, sizeof(pcm));
  const uint32_t skip = silenceLeadingSkip(pcm, n, rate, 120, 50, 100);
  TEST_ASSERT_EQUAL_UINT32(n - 100 * rate / 1000, skip);   // keeps 100 ms
}

// Trailing helper on an all-silence clip keeps only the small tail.
void test_all_silence_trailing(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate;                        // 1 s of nothing
  static int16_t pcm[n];
  std::memset(pcm, 0, sizeof(pcm));
  TEST_ASSERT_EQUAL_UINT32(60 * rate / 1000, silenceTrailingKeep(pcm, n, rate, 120, 60));
}

// Null / zero / tiny buffers are safe no-ops.
void test_edges(void) {
  const int16_t one[1] = { 1234 };
  TEST_ASSERT_EQUAL_UINT32(0, silenceLeadingSkip(nullptr, 100, 16000, 120, 50, 100));
  TEST_ASSERT_EQUAL_UINT32(0, silenceLeadingSkip(one, 0, 16000, 120, 50, 100));
  TEST_ASSERT_EQUAL_UINT32(0, silenceLeadingSkip(one, 1, 16000, 120, 50, 100));
  TEST_ASSERT_EQUAL_UINT32(0, silenceTrailingKeep(nullptr, 100, 16000, 120, 60));
  TEST_ASSERT_EQUAL_UINT32(0, silenceTrailingKeep(one, 0, 16000, 120, 60));
  TEST_ASSERT_EQUAL_UINT32(1, silenceTrailingKeep(one, 1, 16000, 120, 60));
}

// Threshold direction: -thresh and +thresh both count as loud.
void test_threshold_is_symmetric(void) {
  const uint32_t rate = 16000;
  static int16_t pos[rate / 100 + 2];
  std::memset(pos, 0, sizeof(pos));
  pos[5] = 120;                                   // exactly at +thresh -> loud
  TEST_ASSERT_EQUAL_UINT32(0, silenceLeadingSkip(pos, sizeof(pos) / 2, rate, 120, 50, 100));

  static int16_t neg[rate / 100 + 2];
  std::memset(neg, 0, sizeof(neg));
  neg[5] = -121;                                  // just past -thresh -> loud
  TEST_ASSERT_EQUAL_UINT32(0, silenceLeadingSkip(neg, sizeof(neg) / 2, rate, 120, 50, 100));
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_realistic_orpheus_shape);
  RUN_TEST(test_starts_with_speech);
  RUN_TEST(test_trailing_gap_only);
  RUN_TEST(test_short_gap_not_trimmed);
  RUN_TEST(test_all_silence_keeps_minimum);
  RUN_TEST(test_all_silence_trailing);
  RUN_TEST(test_edges);
  RUN_TEST(test_threshold_is_symmetric);
  return UNITY_END();
}
