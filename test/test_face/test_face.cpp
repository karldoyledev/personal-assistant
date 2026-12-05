// Host unit tests for src/face.cpp (the pure Avatar logic, ROADMAP-face.md).
// Follows dev rule §1.6: Arduino-free so it runs under `pio test -e native`
// (and the `native_san` sanitizer gate).
#include <unity.h>
#include "../../src/face.cpp"

void setUp(void) {}
void tearDown(void) {}

// --- per-tier accent colour (LOW green / MEDIUM blue / HARD amber) ---
void test_accent_tiers(void) {
  FaceColor lo  = faceAccentForTier(0);
  FaceColor med = faceAccentForTier(1);
  FaceColor hi  = faceAccentForTier(2);
  TEST_ASSERT_EQUAL_UINT8(90,  lo.r);  TEST_ASSERT_EQUAL_UINT8(220, lo.g);  TEST_ASSERT_EQUAL_UINT8(120, lo.b);
  TEST_ASSERT_EQUAL_UINT8(80,  med.r); TEST_ASSERT_EQUAL_UINT8(150, med.g); TEST_ASSERT_EQUAL_UINT8(255, med.b);
  TEST_ASSERT_EQUAL_UINT8(255, hi.r);  TEST_ASSERT_EQUAL_UINT8(190, hi.g);  TEST_ASSERT_EQUAL_UINT8(80,  hi.b);
}

void test_accent_unknown_falls_back_to_low(void) {
  FaceColor def = faceAccentForTier(99);   // defensive: never an invalid colour
  TEST_ASSERT_EQUAL_UINT8(90,  def.r);
  TEST_ASSERT_EQUAL_UINT8(220, def.g);
  TEST_ASSERT_EQUAL_UINT8(120, def.b);
}

void test_accent_blend_endpoints_and_mid(void) {
  FaceColor a = { 0, 0, 0 }, b = { 100, 100, 100 };
  FaceColor r0 = faceAccentBlend(a, b, 0);     // 100% a
  FaceColor r100 = faceAccentBlend(a, b, 100); // 100% b
  TEST_ASSERT_EQUAL_UINT8(0,   r0.r);
  TEST_ASSERT_EQUAL_UINT8(100, r100.r);
  FaceColor r50 = faceAccentBlend(a, b, 50);
  TEST_ASSERT_EQUAL_UINT8(50, r50.r);          // mid = (0+100)/2
  // clamp: a blend > 100 treats as 100
  FaceColor rBig = faceAccentBlend(a, b, 255);
  TEST_ASSERT_EQUAL_UINT8(100, rBig.r);
}

// --- blink: eyes open except for a brief periodic closure ---
void test_idle_eyes_open_outside_blink(void) {
  const uint32_t now = Face::kBlinkPeriodMs * 3 + (Face::kBlinkClosedMs + 1000);
  FaceParams p = faceParamsFor(ST_IDLE, now, 0, 0);
  TEST_ASSERT_EQUAL(100, p.eyeOpenPct);
}

void test_idle_eyes_close_during_blink(void) {
  // mid-blink: nowMs lands ~halfway through the closure window
  const uint32_t now = Face::kBlinkPeriodMs + Face::kBlinkClosedMs / 2;
  FaceParams p = faceParamsFor(ST_IDLE, now, 0, 0);
  TEST_ASSERT(p.eyeOpenPct < 80);
  TEST_ASSERT(p.eyeOpenPct > 0);
}

void test_blink_reopens(void) {
  const uint32_t now = Face::kBlinkPeriodMs + Face::kBlinkClosedMs + 5;
  FaceParams p = faceParamsFor(ST_IDLE, now, 0, 0);
  TEST_ASSERT_EQUAL(100, p.eyeOpenPct);
}

// --- SPEAK: mouth tracks the playback amplitude ---
void test_speak_mouth_tracks_amp(void) {
  FaceParams quiet = faceParamsFor(ST_SPEAK, 0, 0, 0);
  FaceParams loud  = faceParamsFor(ST_SPEAK, 0, 0, 100);
  FaceParams mid   = faceParamsFor(ST_SPEAK, 0, 0, 50);
  TEST_ASSERT_EQUAL(8,   quiet.mouthOpenPct);   // silence = lips pressed
  TEST_ASSERT_EQUAL(100, loud.mouthOpenPct);    // full-scale = jaws wide
  TEST_ASSERT(quiet.mouthOpenPct < mid.mouthOpenPct);
  TEST_ASSERT(mid.mouthOpenPct < loud.mouthOpenPct);
}

void test_speak_mouth_clamps_amp(void) {
  FaceParams lo = faceParamsFor(ST_SPEAK, 0, 0, -50);
  FaceParams hi = faceParamsFor(ST_SPEAK, 0, 0, 300);
  TEST_ASSERT_EQUAL(8,   lo.mouthOpenPct);
  TEST_ASSERT_EQUAL(100, hi.mouthOpenPct);
}

// --- per-state behaviour ---
void test_idle_mouth_small_and_not_listening(void) {
  FaceParams p = faceParamsFor(ST_IDLE, 0, 0, 0);
  TEST_ASSERT(p.mouthOpenPct >= 8);
  TEST_ASSERT(p.mouthOpenPct <= 16);      // subtle breathing only
  TEST_ASSERT_FALSE(p.listening);
  TEST_ASSERT_EQUAL(0, p.thinkPct);
  TEST_ASSERT(p.breathePct >= 20 && p.breathePct <= 32);   // gentle life
}

void test_listen_flag_and_mouth(void) {
  FaceParams p = faceParamsFor(ST_LISTEN, 0, 0, 0);
  TEST_ASSERT_TRUE(p.listening);
  TEST_ASSERT(p.mouthOpenPct >= 16);      // slightly parted, ready to reply
}

void test_listen_flag_false_elsewhere(void) {
  TEST_ASSERT_FALSE(faceParamsFor(ST_IDLE,  0, 0, 0).listening);
  TEST_ASSERT_FALSE(faceParamsFor(ST_THINK, 0, 0, 0).listening);
  TEST_ASSERT_FALSE(faceParamsFor(ST_SPEAK, 0, 0, 0).listening);
}

void test_think_mouth_closed_and_sweep(void) {
  FaceParams start = faceParamsFor(ST_THINK, 0, 0, 0);
  FaceParams half  = faceParamsFor(ST_THINK, 0, 1250, 0);   // 1250/25 mod 101 = 50
  FaceParams wrap  = faceParamsFor(ST_THINK, 0, 2525, 0);   // 101 mod 101 = 0
  TEST_ASSERT_EQUAL(8,  start.mouthOpenPct);   // lips pressed while thinking
  TEST_ASSERT_EQUAL(0,  start.thinkPct);
  TEST_ASSERT_EQUAL(50, half.thinkPct);        // sweep is deterministic
  TEST_ASSERT_EQUAL(0,  wrap.thinkPct);
}

// --- default accent in faceParamsFor is LOW green (glue overrides per tier) ---
void test_params_default_accent_low(void) {
  FaceParams p = faceParamsFor(ST_IDLE, 0, 0, 0);
  TEST_ASSERT_EQUAL_UINT8(90,  p.accent.r);
  TEST_ASSERT_EQUAL_UINT8(220, p.accent.g);
  TEST_ASSERT_EQUAL_UINT8(120, p.accent.b);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_accent_tiers);
  RUN_TEST(test_accent_unknown_falls_back_to_low);
  RUN_TEST(test_accent_blend_endpoints_and_mid);
  RUN_TEST(test_idle_eyes_open_outside_blink);
  RUN_TEST(test_idle_eyes_close_during_blink);
  RUN_TEST(test_blink_reopens);
  RUN_TEST(test_speak_mouth_tracks_amp);
  RUN_TEST(test_speak_mouth_clamps_amp);
  RUN_TEST(test_idle_mouth_small_and_not_listening);
  RUN_TEST(test_listen_flag_and_mouth);
  RUN_TEST(test_listen_flag_false_elsewhere);
  RUN_TEST(test_think_mouth_closed_and_sweep);
  RUN_TEST(test_params_default_accent_low);
  return UNITY_END();
}