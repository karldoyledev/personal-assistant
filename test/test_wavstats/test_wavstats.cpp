// Host unit tests for src/wavstats.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <cstring>
#include "../../src/wavstats.cpp"

void setUp(void) {}
void tearDown(void) {}

// Nothing to analyze: all-zero stats, zero ms.
void test_empty(void) {
  WavStats st;
  wavStats16(nullptr, 0, 16000, st);
  TEST_ASSERT_EQUAL_UINT32(0, st.n);
  TEST_ASSERT_EQUAL_UINT32(0, st.ms);
  TEST_ASSERT_EQUAL_UINT16(0, st.peakAbs);
  TEST_ASSERT_EQUAL_UINT32(0, st.nearFull);
  TEST_ASSERT_EQUAL_UINT32(0, st.quiet);

  const int16_t pcm[4] = {100, -100, 100, -100};
  wavStats16(pcm, 0, 16000, st);
  TEST_ASSERT_EQUAL_UINT32(0, st.n);
  TEST_ASSERT_EQUAL_UINT32(0, st.ms);
}

// An all-silent window counts fully in quiet and peaks at 0.
void test_all_silent(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate;                    // exactly 1000 ms
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) pcm[i] = 20;   // padding noise floor
  WavStats st;
  wavStats16(pcm, n, rate, st);
  TEST_ASSERT_EQUAL_UINT32(n, st.n);
  TEST_ASSERT_EQUAL_UINT32(1000, st.ms);
  TEST_ASSERT_EQUAL_UINT16(20, st.peakAbs);
  TEST_ASSERT_EQUAL_UINT32(0, st.nearFull);
  TEST_ASSERT_EQUAL_UINT32(n, st.quiet);      // |20| <= 120 -> all quiet
}

// A full-scale square wave trips the near-full counter on every sample.
void test_full_scale_square(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate / 2;                // 500 ms
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) pcm[i] = (i & 1) ? -32768 : 32767;
  WavStats st;
  wavStats16(pcm, n, rate, st);
  TEST_ASSERT_EQUAL_UINT32(500, st.ms);
  TEST_ASSERT_EQUAL_UINT16(32768, st.peakAbs);
  TEST_ASSERT_EQUAL_UINT32(n, st.nearFull);   // all |v| >= 32750
  TEST_ASSERT_EQUAL_UINT32(0, st.quiet);      // none <= 120
}

// Clean mid-level speech-like square: peak is exact, neither counter trips.
void test_mid_level_square(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate;                    // 1000 ms
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) pcm[i] = (i % 40 < 20) ? 6000 : -6000;
  WavStats st;
  wavStats16(pcm, n, rate, st);
  TEST_ASSERT_EQUAL_UINT32(1000, st.ms);
  TEST_ASSERT_EQUAL_UINT16(6000, st.peakAbs);
  TEST_ASSERT_EQUAL_UINT32(0, st.nearFull);
  TEST_ASSERT_EQUAL_UINT32(0, st.quiet);      // |6000| is neither quiet nor near-full
}

// Threshold boundaries: 120 IS quiet, 121 is not; 32749 is not near-full,
// 32750 IS. A single sample of each lands in exactly one bucket.
void test_threshold_boundaries(void) {
  const int16_t pcm[8] = {120, 121, 32749, 32750, -120, -121, -32749, -32750};
  WavStats st;
  wavStats16(pcm, 8, 16000, st);
  TEST_ASSERT_EQUAL_UINT16(32750, st.peakAbs);
  TEST_ASSERT_EQUAL_UINT32(2, st.quiet);      // +120 and -120
  TEST_ASSERT_EQUAL_UINT32(2, st.nearFull);   // +32750 and -32750
}

// Duration rounding: single sample at 16 kHz is 0 ms (integer floor); a
// 500 ms window is 500 ms; rate 0 yields ms 0.
void test_duration_rounding(void) {
  const int16_t one[1] = {100};
  WavStats st;
  wavStats16(one, 1, 16000, st);
  TEST_ASSERT_EQUAL_UINT32(0, st.ms);         // 1*1000/16000 = 0

  const uint32_t n = 8000;
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) pcm[i] = 0;
  wavStats16(pcm, n, 16000, st);
  TEST_ASSERT_EQUAL_UINT32(500, st.ms);

  wavStats16(pcm, n, 0, st);                  // no rate -> ms disabled
  TEST_ASSERT_EQUAL_UINT32(0, st.ms);
}

// Realistic Orpheus-like shape: 700 ms quiet lead + loud speech + 500 ms
// quiet tail — matches the live 2026-12-05 reply mix (~50% quiet).
void test_realistic_shape(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate * 3;                // 3 s
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t tMs = i * 1000 / rate;
    if (tMs >= 700 && tMs < 700 + 1800)
      pcm[i] = (i % 40 < 20) ? 4000 : -4000;
    else
      pcm[i] = 20;
  }
  WavStats st;
  wavStats16(pcm, n, rate, st);
  TEST_ASSERT_EQUAL_UINT16(4000, st.peakAbs);
  TEST_ASSERT_EQUAL_UINT32(0, st.nearFull);
  // Quiet = 1.2 s of 3 s = 40% exactly (700 ms lead + 500 ms tail).
  const uint32_t expectQuiet = (1200 * rate) / 1000;
  TEST_ASSERT_TRUE(st.quiet >= expectQuiet - rate / 100 &&
                   st.quiet <= expectQuiet + rate / 100);
}

// Fill `pcm` (n samples @ rate) with an alternating talk/dead-air pattern of
// `talkMs`+`deadMs` windows, approximating a pause-packed render (~50% quiet).
static void fillGapped(int16_t* pcm, uint32_t n, uint32_t rate,
                       uint32_t talkMs, uint32_t deadMs) {
  const uint32_t cycleSamples = (talkMs + deadMs) * rate / 1000;
  const uint32_t talkSamples  = talkMs * rate / 1000;
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t c = i % cycleSamples;
    pcm[i] = (c < talkSamples) ? ((i % 40 < 20) ? 4000 : -4000) : 20;
  }
}

// v1.12.0 anomaly rules — the measured live shapes: the NORMAL Orpheus reply
// (5.28 s, ~27% quiet) must NOT trip, and the 2x pause-packed draw (~10 s,
// ~50% quiet, 16 input chars) MUST trip.
void test_anomaly_normal_orpheus_not_tripped(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate * 5;                // 5 s
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t tMs = i * 1000 / rate;
    if (tMs >= 510 && tMs < 510 + 4500)      // dense speech (~90% of the clip)
      pcm[i] = (i % 40 < 20) ? 4000 : -4000;
    else
      pcm[i] = 20;
  }
  WavStats st;
  wavStats16(pcm, n, rate, st);
  TEST_ASSERT_EQUAL_UINT32(5000, st.ms);
  TEST_ASSERT_FALSE(wavAnomalous(st, rate, 16)); // ~9% quiet AND 5 s << 16*550 ms
}

// v1.14.1 regression that this cadence bound fixes: a NATURALLY pausy voice
// (hannah renders ~46-54% quiet on every draw, measured live 2026-12-05:
// "Sure! 2+2 equals 4." = 6.0 s / 54%) must NOT be re-requested. Same ~50%
// quiet shape as the 2x test below, but the DURATION is normal for its 22
// chars (6 s << 22*550 ms), so under the OLD quiet-only rule this tripped and
// doubled every hop with a byte-identical re-render.
void test_anomaly_pausy_voice_not_tripped(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate * 6;                // 6 s
  static int16_t pcm[n];
  fillGapped(pcm, n, rate, 500, 500);         // ~50% quiet, natural cadence
  WavStats st;
  wavStats16(pcm, n, rate, st);
  TEST_ASSERT_EQUAL_UINT32(6000, st.ms);
  TEST_ASSERT_TRUE(st.quiet * 100 >= st.n * 45);      // would have tripped the old rule
  TEST_ASSERT_FALSE(wavAnomalous(st, rate, 22));      // 6000 ms << 22 chars * 550
}

// The REAL 2x-length signature: same ~50% quiet, but 10 s for 16 chars
// (>= 16*550 ms) — the documented 2026-12-05 bad draw. MUST trip.
void test_anomaly_pause_packed_trips(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate * 10;               // 10 s
  static int16_t pcm[n];
  fillGapped(pcm, n, rate, 500, 500);         // ~50% quiet
  WavStats st;
  wavStats16(pcm, n, rate, st);
  TEST_ASSERT_EQUAL_UINT32(10000, st.ms);
  TEST_ASSERT_TRUE(wavAnomalous(st, rate, 16));  // 10000 ms >= 16*550 AND ~50% quiet
}

// Garbage: a reply shorter than 40 ms of PCM is always anomalous.
void test_anomaly_very_short_trips(void) {
  const int16_t pcm[8] = {100, -100, 100, -100, 100, -100, 100, -100};   // 8 samples = <1 ms
  WavStats st;
  wavStats16(pcm, 8, 16000, st);
  TEST_ASSERT_TRUE(wavAnomalous(st, 16000, 0));   // inputChars 0: cadence rule skipped, short still trips
}

// Total silence over >= 250 ms trips the silent-reply rule.
void test_anomaly_all_silent_trips(void) {
  const uint32_t rate = 16000;
  const uint32_t n = rate;                    // 1 s of zeros
  static int16_t pcm[n];
  for (uint32_t i = 0; i < n; i++) pcm[i] = 0;
  WavStats st;
  wavStats16(pcm, n, rate, st);
  TEST_ASSERT_TRUE(wavAnomalous(st, rate, 16));
}

// Empty stats are never anomalous (no data to judge).
void test_anomaly_empty_false(void) {
  WavStats st;
  wavStats16(nullptr, 0, 16000, st);
  TEST_ASSERT_FALSE(wavAnomalous(st, 16000, 16));
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_empty);
  RUN_TEST(test_all_silent);
  RUN_TEST(test_full_scale_square);
  RUN_TEST(test_mid_level_square);
  RUN_TEST(test_threshold_boundaries);
  RUN_TEST(test_duration_rounding);
  RUN_TEST(test_realistic_shape);
  RUN_TEST(test_anomaly_normal_orpheus_not_tripped);
  RUN_TEST(test_anomaly_pausy_voice_not_tripped);
  RUN_TEST(test_anomaly_pause_packed_trips);
  RUN_TEST(test_anomaly_very_short_trips);
  RUN_TEST(test_anomaly_all_silent_trips);
  RUN_TEST(test_anomaly_empty_false);
  return UNITY_END();
}
