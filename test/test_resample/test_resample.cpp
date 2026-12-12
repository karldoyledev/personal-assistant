// Host unit tests for src/resample.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include "../../src/resample.cpp"

void setUp(void) {}
void tearDown(void) {}

// A 2x upsample of a linear ramp: positions k*0.5 -> exact interpolation,
// ending on the last input sample (duration preserved: 3 intervals @ 8k == 6
// intervals @ 16k).
void test_upsample_2x_ramp(void) {
  const int16_t in[4] = { 0, 2, 4, 6 };
  int16_t out[8];
  const uint32_t n = resampleMono16(in, 4, 8000, 16000, out);
  TEST_ASSERT_EQUAL_UINT32(7, n);                       // count formula
  TEST_ASSERT_EQUAL_UINT32(7, resampleOutCount(4, 8000, 16000));
  const int16_t exp[7] = { 0, 1, 2, 3, 4, 5, 6 };       // exact linear interpolants
  TEST_ASSERT_EQUAL_MEMORY(exp, out, sizeof(exp));
}

// A 2x downsample of a linear ramp: positions k*2 -> picks every 2nd sample.
void test_downsample_2x_ramp(void) {
  const int16_t in[4] = { 0, 1, 2, 3 };
  int16_t out[8];
  const uint32_t n = resampleMono16(in, 4, 16000, 8000, out);
  TEST_ASSERT_EQUAL_UINT32(2, n);
  TEST_ASSERT_EQUAL_UINT32(2, resampleOutCount(4, 16000, 8000));
  TEST_ASSERT_EQUAL_INT16(0, out[0]);
  TEST_ASSERT_EQUAL_INT16(2, out[1]);
}

// The realistic case this fix exists for: 24 kHz (Groq/OpenAI/Gemini default)
// TTS WAV downsampled to the board's 16 kHz. A 24000-sample 1 s signal must
// become 16000 samples and, for a constant DC, every output must be identical.
void test_downsample_24k_to_16k_dc(void) {
  const uint32_t inN = 24000;
  static int16_t in[24000];
  for (uint32_t i = 0; i < inN; i++) in[i] = 1234;

  const uint32_t outN = resampleOutCount(inN, 24000, 16000);
  TEST_ASSERT_EQUAL_UINT32(16000, outN);               // 1 s at both rates
  static int16_t out[16000];
  TEST_ASSERT_EQUAL_UINT32(outN, resampleMono16(in, inN, 24000, 16000, out));
  for (uint32_t i = 0; i < outN; i++)
    TEST_ASSERT_EQUAL_INT16(1234, out[i]);             // DC stays DC
}

// No-op: same rate must copy through unchanged (and be size-exact).
void test_same_rate_copy(void) {
  const int16_t in[5] = { -3, 1000, -32768, 32767, 7 };
  int16_t out[5];
  TEST_ASSERT_EQUAL_UINT32(5, resampleOutCount(5, 16000, 16000));
  TEST_ASSERT_EQUAL_UINT32(5, resampleMono16(in, 5, 16000, 16000, out));
  TEST_ASSERT_EQUAL_MEMORY(in, out, sizeof(in));
}

// FOUNDATION §1.6 canary: the writer must touch ONLY [0, outN). Allocate the
// exact nominal size, guard it with sentinels, and fail if any sentinel moved.
void test_output_canary_exact_size(void) {
  const uint32_t inN = 8000, src = 24000, dst = 16000;
  static int16_t in[8000];
  for (uint32_t i = 0; i < inN; i++) in[i] = (int16_t)(i * 3);

  const uint32_t outN = resampleOutCount(inN, src, dst);
  TEST_ASSERT_EQUAL_UINT32(5333, outN);               // ceil(7999*16000/24000)
  // out[0..outN) live data + 16 sentinel slots beyond the nominal end.
  static int16_t buf[5333 + 16];
  const uint16_t sentinel = 0x5A5A;
  for (size_t i = 0; i < sizeof(buf) / sizeof(buf[0]); i++) buf[i] = (int16_t)sentinel;
  int16_t* out = buf;

  TEST_ASSERT_EQUAL_UINT32(outN, resampleMono16(in, inN, src, dst, out));

  // Every byte PAST the nominal outN must still hold the sentinel untouched.
  for (size_t i = outN; i < sizeof(buf) / sizeof(buf[0]); i++)
    TEST_ASSERT_EQUAL_INT16(sentinel, buf[i]);
  // And the written region is non-trivial (ramp sampled down).
  TEST_ASSERT_EQUAL_INT16(0, out[0]);
  TEST_ASSERT_NOT_EQUAL(0, out[outN - 1]);
}

// Edge cases: empty input, single sample.
void test_edges(void) {
  int16_t out[4] = { 0, 0, 0, 0 };
  TEST_ASSERT_EQUAL_UINT32(0, resampleOutCount(0, 16000, 8000));
  TEST_ASSERT_EQUAL_UINT32(0, resampleOutCount(5, 0, 8000));
  TEST_ASSERT_EQUAL_UINT32(0, resampleOutCount(5, 16000, 0));
  TEST_ASSERT_EQUAL_UINT32(0, resampleMono16(nullptr, 5, 16000, 8000, out));

  const int16_t one[1] = { -77 };
  TEST_ASSERT_EQUAL_UINT32(1, resampleOutCount(1, 16000, 8000));
  TEST_ASSERT_EQUAL_UINT32(1, resampleMono16(one, 1, 16000, 8000, out));
  TEST_ASSERT_EQUAL_INT16(-77, out[0]);
}

// A larger non-trivial correctness check: a sine at 24 kHz downsampled to
// 16 kHz must stay the same duration and hit its extrema (not clip / zero out).
void test_sine_24k_downsample_duration(void) {
  const uint32_t inN = 48000;                    // 2 s @ 24 kHz
  static int16_t in[48000];
  for (uint32_t i = 0; i < inN; i++) {
    double t = (double)i / 24000.0;
    in[i] = (int16_t)(30000.0 * sin(2.0 * 3.14159265358979 * 440.0 * t));
  }
  const uint32_t outN = resampleOutCount(inN, 24000, 16000);
  TEST_ASSERT_EQUAL_UINT32(32000, outN);         // 2 s @ 16 kHz
  static int16_t out[32000];
  TEST_ASSERT_EQUAL_UINT32(outN, resampleMono16(in, inN, 24000, 16000, out));

  int16_t peak = 0, trough = 0;
  for (uint32_t i = 0; i < outN; i++) {
    if (out[i] > peak) peak = out[i];
    if (out[i] < trough) trough = out[i];
  }
  TEST_ASSERT_TRUE(peak >= 29000);               // near +full-scale kept
  TEST_ASSERT_TRUE(trough <= -29000);
}

// Stereo 16-bit at the right rate -> pure downmix ((L+R)/2), same count.
void test_stereo_downmix_same_rate(void) {
  const int16_t in[6] = { 100, 200, 300, 400, 500, 600 };   // (L,R) x3
  int16_t out[8];
  TEST_ASSERT_EQUAL_UINT32(3, resampleToMonoCount(3, 2, 16000, 16000));
  TEST_ASSERT_EQUAL_UINT32(3, resampleToMono16(in, 3, 2, 16000, 16000, out));
  TEST_ASSERT_EQUAL_INT16(150, out[0]);
  TEST_ASSERT_EQUAL_INT16(350, out[1]);
  TEST_ASSERT_EQUAL_INT16(550, out[2]);
}

// Stereo 24 kHz DC (the realistic TTS shape that the old mono-only guard
// skipped) -> downmix + resample to 16000 mono samples of the same DC value.
void test_stereo_24k_to_16k_dc(void) {
  const uint32_t frames = 24000;                 // 1 s @ 24 kHz stereo
  static int16_t in[24000 * 2];
  for (uint32_t f = 0; f < frames; f++) { in[2 * f] = 800; in[2 * f + 1] = 1000; }
  const uint32_t outN = resampleToMonoCount(frames, 2, 24000, 16000);
  TEST_ASSERT_EQUAL_UINT32(16000, outN);         // still 1 s @ 16 kHz mono
  static int16_t out[16000];
  TEST_ASSERT_EQUAL_UINT32(outN, resampleToMono16(in, frames, 2, 24000, 16000, out));
  // Downmix of (800+1000)/2 = 900, preserved through resample.
  for (uint32_t i = 0; i < outN; i++)
    TEST_ASSERT_EQUAL_INT16(900, out[i]);
}

// FOUNDATION §1.6 canary for the stereo->mono path: writer must only touch
// [0, outN) of the caller's buffer.
void test_stereo_canary_exact_size(void) {
  const uint32_t frames = 4000;                  // 0.25 s @ 16 kHz stereo
  static int16_t in[4000 * 2];
  for (uint32_t f = 0; f < frames; f++) { in[2 * f] = (int16_t)f; in[2 * f + 1] = (int16_t)(f * 2); }
  const uint32_t outN = resampleToMonoCount(frames, 2, 16000, 16000);
  TEST_ASSERT_EQUAL_UINT32(4000, outN);          // downmix-only keeps the count
  static int16_t buf[4000 + 16];
  const uint16_t sentinel = 0xA5A5;
  for (size_t i = 0; i < sizeof(buf) / sizeof(buf[0]); i++) buf[i] = (int16_t)sentinel;
  TEST_ASSERT_EQUAL_UINT32(outN, resampleToMono16(in, frames, 2, 16000, 16000, buf));
  for (size_t i = outN; i < sizeof(buf) / sizeof(buf[0]); i++)
    TEST_ASSERT_EQUAL_INT16(sentinel, buf[i]);   // nothing beyond outN touched
  TEST_ASSERT_EQUAL_INT16(0, buf[0]);            // (0 + 0)/2
  TEST_ASSERT_EQUAL_INT16(5998, buf[outN - 1]);  // (3999 + 7998)/2
}

// Canary (ROADMAP-hardening B3): out sized exactly by the count function, for
// every short input and the rate pairs that round differently.
void test_canary_rate_matrix(void) {
  const uint32_t rates[] = { 8000, 11025, 16000, 22050, 24000, 44100, 48000 };
  std::vector<int16_t> in(2 * 64, 1234);
  for (uint32_t src : rates)
    for (uint32_t dst : rates)
      for (uint32_t frames = 1; frames <= 64; frames++)
        for (uint32_t ch = 1; ch <= 2; ch++) {
          const uint32_t n = resampleToMonoCount(frames, ch, src, dst);
          CanaryBuf b(n * sizeof(int16_t));
          TEST_ASSERT_EQUAL_UINT32(n, resampleToMono16(in.data(), frames, ch, src, dst, b.i16()));
          TEST_ASSERT_TRUE(b.intact());
          TEST_ASSERT_EQUAL_INT16(1234, b.i16()[n - 1]);       // filled to the end
        }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_upsample_2x_ramp);
  RUN_TEST(test_downsample_2x_ramp);
  RUN_TEST(test_downsample_24k_to_16k_dc);
  RUN_TEST(test_same_rate_copy);
  RUN_TEST(test_output_canary_exact_size);
  RUN_TEST(test_edges);
  RUN_TEST(test_sine_24k_downsample_duration);
  RUN_TEST(test_stereo_downmix_same_rate);
  RUN_TEST(test_stereo_24k_to_16k_dc);
  RUN_TEST(test_stereo_canary_exact_size);
  RUN_TEST(test_canary_rate_matrix);
  return UNITY_END();
}