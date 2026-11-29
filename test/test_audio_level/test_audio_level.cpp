// Host unit tests for src/audio_level.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include "../../src/audio_level.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_silence(void) {
  const int16_t s[4] = { 0, 0, 0, 0 };
  LevelStats st = levelStats(s, 4);
  TEST_ASSERT_EQUAL_UINT32(4, st.n);
  TEST_ASSERT_EQUAL_INT32(0, st.peak);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, (float)st.rms);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, (float)st.avg);
}

void test_constant_level(void) {
  const int16_t s[4] = { 1000, -1000, 1000, -1000 };
  LevelStats st = levelStats(s, 4);
  TEST_ASSERT_EQUAL_UINT32(4, st.n);
  TEST_ASSERT_EQUAL_INT32(1000, st.peak);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1000.0f, (float)st.rms);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1000.0f, (float)st.avg);
}

void test_mixed_level(void) {
  const int16_t s[2] = { 3000, 4000 };
  LevelStats st = levelStats(s, 2);
  TEST_ASSERT_EQUAL_INT32(4000, st.peak);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3500.0f, (float)st.avg);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3535.534f, (float)st.rms);   // sqrt(12.5e6)
}

void test_extremes_do_not_overflow(void) {
  // INT16_MIN absolute value is 32768, which overflows int16 but not int64.
  const int16_t s[2] = { INT16_MIN, INT16_MAX };
  LevelStats st = levelStats(s, 2);
  TEST_ASSERT_EQUAL_INT32(32768, st.peak);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 32768.0f, (float)st.rms);
}

void test_null_batch_is_empty(void) {
  LevelStats st = levelStats(NULL, 100);
  TEST_ASSERT_EQUAL_UINT32(0, st.n);
  TEST_ASSERT_EQUAL_INT32(0, st.peak);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, (float)st.rms);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, (float)st.avg);
}

void test_accum_matches_batch(void) {
  const int16_t s[6] = { 100, -200, 300, -400, 500, -600 };
  LevelStats batch = levelStats(s, 6);

  LevelAccum acc;
  for (int i = 0; i < 6; i++) acc.add(s[i]);

  TEST_ASSERT_EQUAL_UINT32(batch.n, acc.count());
  TEST_ASSERT_EQUAL_INT32(batch.peak, acc.peak());
  LevelStats st = acc.stats();
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, (float)batch.rms, (float)st.rms);
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, (float)batch.avg, (float)st.avg);
}

void test_accum_reset(void) {
  LevelAccum acc;
  acc.add(1000);
  acc.reset();
  TEST_ASSERT_EQUAL_UINT32(0, acc.count());
  TEST_ASSERT_EQUAL_INT32(0, acc.peak());
  LevelStats st = acc.stats();
  TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0f, (float)st.rms);
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_silence);
  RUN_TEST(test_constant_level);
  RUN_TEST(test_mixed_level);
  RUN_TEST(test_extremes_do_not_overflow);
  RUN_TEST(test_null_batch_is_empty);
  RUN_TEST(test_accum_matches_batch);
  RUN_TEST(test_accum_reset);
  return UNITY_END();
}
