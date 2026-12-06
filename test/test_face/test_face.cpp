// Host unit tests for src/face.cpp (the pure Avatar logic, ROADMAP-face.md).
// Follows dev rule §1.6: Arduino-free so it runs under `pio test -e native`
// (and the `native_san` sanitizer gate).
#include <unity.h>
#include <cstring>
#include "../../src/face.cpp"
// The RETRO-family sprite art is pure data — host-verify its grid shape too
// (every folder row must be exactly 20 chars of valid painter roles).
#include "../../src/face_retro_art.h"
#include "../../src/face_anki_art.h"
#include "../../src/face_tamagotchi_art.h"
#include "../../src/face_bmo_art.h"
#include "../../src/face_aibo_art.h"
#include "../../src/face_eyes_art.h"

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

// --- (v1.16.0) mood per state ---
void test_mood_maps_state(void) {
  TEST_ASSERT_EQUAL(FACE_CALM,  faceParamsFor(ST_IDLE,  0, 0, 0).mood);
  TEST_ASSERT_EQUAL(FACE_ALERT, faceParamsFor(ST_LISTEN, 0, 0, 0).mood);
  TEST_ASSERT_EQUAL(FACE_THINK, faceParamsFor(ST_THINK, 0, 0, 0).mood);
  TEST_ASSERT_EQUAL(FACE_TALK,  faceParamsFor(ST_SPEAK, 0, 0, 0).mood);
}

void test_mood_sad_override(void) {
  FaceParams p = faceParamsFor(ST_THINK, 0, 0, 0, true);   // sad wins over any state
  TEST_ASSERT_EQUAL(FACE_SAD, p.mood);
  TEST_ASSERT_EQUAL(FACE_CALM, faceParamsFor(ST_IDLE, 0, 0, 0, false).mood);
}

void test_gaze_by_state(void) {
  // THINK looks up-right; SPEAK looks down (at you); LISTEN centres.
  FaceParams th = faceParamsFor(ST_THINK, 0, 0, 0);
  FaceParams sp = faceParamsFor(ST_SPEAK, 0, 0, 0);
  FaceParams li = faceParamsFor(ST_LISTEN, 0, 0, 0);
  TEST_ASSERT_EQUAL(2,  th.gazeDx);
  TEST_ASSERT_EQUAL(-2, th.gazeDy);
  TEST_ASSERT_EQUAL(0,  sp.gazeDx);
  TEST_ASSERT_EQUAL(1,  sp.gazeDy);
  TEST_ASSERT_EQUAL(0,  li.gazeDx);
  TEST_ASSERT_EQUAL(0,  li.gazeDy);
}

void test_gaze_idle_drifts_deterministically(void) {
  // Idle gazes step through -3..3 (x, every 800 ms) and -1..1 (y, every 2.4 s).
  FaceParams a = faceParamsFor(ST_IDLE, 0,      0, 0);
  FaceParams b = faceParamsFor(ST_IDLE, 800,    0, 0);
  FaceParams c = faceParamsFor(ST_IDLE, 1600,   0, 0);
  FaceParams y1 = faceParamsFor(ST_IDLE, 2400,  0, 0);   // y steps +1 every 2.4 s
  FaceParams y2 = faceParamsFor(ST_IDLE, 4800,  0, 0);
  TEST_ASSERT_EQUAL(-3, a.gazeDx);
  TEST_ASSERT_EQUAL(-1, a.gazeDy);                        // drift starts at -1
  TEST_ASSERT_EQUAL(-2, b.gazeDx);
  TEST_ASSERT_EQUAL(-1, c.gazeDx);
  TEST_ASSERT_EQUAL(0,  y1.gazeDy);
  TEST_ASSERT_EQUAL(1,  y2.gazeDy);
  TEST_ASSERT(a.gazeDx >= -3 && a.gazeDx <= 3);
  TEST_ASSERT(a.gazeDy >= -1 && a.gazeDy <= 1);
}

void test_gaze_sad_droops(void) {
  FaceParams p = faceParamsFor(ST_IDLE, 0, 0, 0, true);
  TEST_ASSERT_EQUAL(0, p.gazeDx);
  TEST_ASSERT_EQUAL(2, p.gazeDy);
}

// --- (v1.19.0) skin registry (dot | retro | ring | anki | tamagotchi | bmo | aibo) ---

// Every RETRO-family sprite skin must be >= 7 frames x 20 rows x exactly 20
// chars of valid painter roles (the painter assumes this grid; a short/long/
// bad row would paint wrong on the board, so the host suite refuses to ship
// it). EYES has 10 frames (full-Anki behaviour) — hence the >= 7 check.
static void checkArtShape(const char* name, const char* const* const* frames, int n) {
  TEST_ASSERT_TRUE_MESSAGE(n >= 7, name);
  for (int f = 0; f < n; ++f)
    for (int y = 0; y < 20; ++y) {
      const char* row = frames[f][y];
      TEST_ASSERT_NOT_NULL_MESSAGE(row, name);
      TEST_ASSERT_EQUAL_INT_MESSAGE(20, (int)strlen(row), name);
      for (int x = 0; x < 20; ++x) {
        const char c = row[x];
        TEST_ASSERT_TRUE_MESSAGE(
            c == '.' || c == '#' || c == 'D' || c == 'B' || c == 'C' || c == 'm',
            name);
      }
    }
}

void test_sprite_art_shape(void) {
  checkArtShape("retro",      kRetroFrames,      kRetroFrameCount);
  checkArtShape("anki",       kAnkiFrames,       kAnkiFrameCount);
  checkArtShape("tamagotchi", kTamagotchiFrames, kTamagotchiFrameCount);
  checkArtShape("bmo",        kBmoFrames,        kBmoFrameCount);
  checkArtShape("aibo",       kAiboFrames,       kAiboFrameCount);
  checkArtShape("eyes",       kEyesFrames,       kEyesFrameCount);
}

void test_skin_count(void) {
  TEST_ASSERT_EQUAL(8, kFaceSkinCount);
}

void test_skin_names(void) {
  TEST_ASSERT_EQUAL_STRING("dot",        faceSkinName(FACE_SKIN_DOT));
  TEST_ASSERT_EQUAL_STRING("retro",      faceSkinName(FACE_SKIN_RETRO));
  TEST_ASSERT_EQUAL_STRING("ring",       faceSkinName(FACE_SKIN_RING));
  TEST_ASSERT_EQUAL_STRING("anki",       faceSkinName(FACE_SKIN_ANKI));
  TEST_ASSERT_EQUAL_STRING("tamagotchi", faceSkinName(FACE_SKIN_TAMAGOTCHI));
  TEST_ASSERT_EQUAL_STRING("bmo",        faceSkinName(FACE_SKIN_BMO));
  TEST_ASSERT_EQUAL_STRING("aibo",       faceSkinName(FACE_SKIN_AIBO));
  TEST_ASSERT_EQUAL_STRING("eyes",       faceSkinName(FACE_SKIN_EYES));
  TEST_ASSERT_EQUAL_STRING("?",          faceSkinName(8));     // defensive
  TEST_ASSERT_EQUAL_STRING("?",          faceSkinName(-1));
}

void test_skin_index_for_name(void) {
  TEST_ASSERT_EQUAL(FACE_SKIN_DOT,        faceSkinIndexForName("dot"));
  TEST_ASSERT_EQUAL(FACE_SKIN_RETRO,      faceSkinIndexForName("retro"));
  TEST_ASSERT_EQUAL(FACE_SKIN_RING,       faceSkinIndexForName("ring"));
  TEST_ASSERT_EQUAL(FACE_SKIN_ANKI,       faceSkinIndexForName("anki"));
  TEST_ASSERT_EQUAL(FACE_SKIN_TAMAGOTCHI, faceSkinIndexForName("tamagotchi"));
  TEST_ASSERT_EQUAL(FACE_SKIN_BMO,        faceSkinIndexForName("bmo"));
  TEST_ASSERT_EQUAL(FACE_SKIN_AIBO,       faceSkinIndexForName("aibo"));
  TEST_ASSERT_EQUAL(FACE_SKIN_EYES,       faceSkinIndexForName("eyes"));
  TEST_ASSERT_EQUAL(-1,                   faceSkinIndexForName("glow"));  // removed skin
  TEST_ASSERT_EQUAL(-1,                   faceSkinIndexForName(nullptr));
  TEST_ASSERT_EQUAL(-1,                   faceSkinIndexForName(""));
}

void test_skin_next_wraps(void) {
  TEST_ASSERT_EQUAL(FACE_SKIN_RETRO,      faceSkinNextIndex(FACE_SKIN_DOT));
  TEST_ASSERT_EQUAL(FACE_SKIN_RING,       faceSkinNextIndex(FACE_SKIN_RETRO));
  TEST_ASSERT_EQUAL(FACE_SKIN_ANKI,       faceSkinNextIndex(FACE_SKIN_RING));
  TEST_ASSERT_EQUAL(FACE_SKIN_TAMAGOTCHI, faceSkinNextIndex(FACE_SKIN_ANKI));
  TEST_ASSERT_EQUAL(FACE_SKIN_BMO,        faceSkinNextIndex(FACE_SKIN_TAMAGOTCHI));
  TEST_ASSERT_EQUAL(FACE_SKIN_AIBO,       faceSkinNextIndex(FACE_SKIN_BMO));
  TEST_ASSERT_EQUAL(FACE_SKIN_EYES,       faceSkinNextIndex(FACE_SKIN_AIBO));
  TEST_ASSERT_EQUAL(FACE_SKIN_DOT,        faceSkinNextIndex(FACE_SKIN_EYES));  // wraps
  TEST_ASSERT_EQUAL(FACE_SKIN_TAMAGOTCHI, faceSkinNextIndex(99));   // wraps from 0 (100%8=4)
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
  RUN_TEST(test_mood_maps_state);
  RUN_TEST(test_mood_sad_override);
  RUN_TEST(test_gaze_by_state);
  RUN_TEST(test_gaze_idle_drifts_deterministically);
  RUN_TEST(test_gaze_sad_droops);
  RUN_TEST(test_skin_names);
  RUN_TEST(test_skin_index_for_name);
  RUN_TEST(test_skin_next_wraps);
  RUN_TEST(test_skin_count);
  RUN_TEST(test_sprite_art_shape);
  return UNITY_END();
}