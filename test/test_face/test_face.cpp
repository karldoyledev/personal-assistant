// Host unit tests for src/face.cpp (the pure Avatar logic, ROADMAP-face.md).
// Follows dev rule §1.6: Arduino-free so it runs under `pio test -e native`
// (and the `native_san` sanitizer gate).
#include <unity.h>
#include <cstring>
#include "../../src/face.cpp"
// (v1.24.0) The EYES face is now two procedural LVGL discs — there is no
// sprite-art file any more, so the old kEyesFrames art-shape canary is gone.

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
  // (v1.27.0) LISTEN at t=0 is SURPRISED ("oh!"), settling to ALERT after the
  // surprise window; THINK/SPEAK map as before.
  TEST_ASSERT_EQUAL(FACE_SURPRISED, faceParamsFor(ST_LISTEN, 0, 0, 0).mood);
  TEST_ASSERT_EQUAL(FACE_ALERT, faceParamsFor(ST_LISTEN, 0, Face::kSurpriseMs + 10, 0).mood);
  TEST_ASSERT_EQUAL(FACE_THINK, faceParamsFor(ST_THINK, 0, 0, 0).mood);
  TEST_ASSERT_EQUAL(FACE_TALK,  faceParamsFor(ST_SPEAK, 0, 0, 0).mood);
}

// --- (v1.27.0) kawaii-expression moods ---
void test_mood_happy_after_reply(void) {
  // HAPPY only applies while IDLE (the reply just finished).
  TEST_ASSERT_EQUAL(FACE_HAPPY, faceParamsFor(ST_IDLE, 0, 0, 0, false, true).mood);
  // Other states ignore the happy flag (their own mood wins).
  TEST_ASSERT_EQUAL(FACE_TALK,  faceParamsFor(ST_SPEAK, 0, 0, 0, false, true).mood);
  // Sad always beats happy.
  TEST_ASSERT_EQUAL(FACE_SAD,   faceParamsFor(ST_IDLE, 0, 0, 0, true, true).mood);
}

void test_mood_surprise_window(void) {
  TEST_ASSERT_EQUAL(FACE_SURPRISED,
                    faceParamsFor(ST_LISTEN, 0, Face::kSurpriseMs - 1, 0).mood);
  TEST_ASSERT_EQUAL(FACE_ALERT,
                    faceParamsFor(ST_LISTEN, 0, Face::kSurpriseMs, 0).mood);
  // Surprised mouth is a round "o" (45); settled listening is parted (16).
  TEST_ASSERT_EQUAL(45, faceParamsFor(ST_LISTEN, 0, 0, 0).mouthOpenPct);
  TEST_ASSERT_EQUAL(16, faceParamsFor(ST_LISTEN, 0, Face::kSurpriseMs, 0).mouthOpenPct);
}

void test_mood_sleepy_after_long_idle(void) {
  TEST_ASSERT_EQUAL(FACE_CALM,
                    faceParamsFor(ST_IDLE, 0, Face::kSleepyIdleMs - 1, 0).mood);
  TEST_ASSERT_EQUAL(FACE_SLEEPY,
                    faceParamsFor(ST_IDLE, 0, Face::kSleepyIdleMs, 0).mood);
  // (v1.41.0) asleep looks straight ahead (no droop); still sleepy later on.
  FaceParams sz = faceParamsFor(ST_IDLE, 0, Face::kSleepyIdleMs * 2, 0);
  TEST_ASSERT_EQUAL(FACE_SLEEPY, sz.mood);
  TEST_ASSERT_EQUAL(0, sz.gazeDy);
}

// (v1.41.0) floating Zs: rise + grow + fade, staggered, index clamped.
void test_zzz_rise_grow_fade(void) {
  // Z 0 at the start of its cycle: at the origin, small, invisible.
  FaceZzz a = faceZzzAt(0, 0);
  TEST_ASSERT_EQUAL(0, a.sizeIdx);
  TEST_ASSERT_EQUAL(0, a.opa);
  TEST_ASSERT(a.dy == 0);
  // Mid-rise: fully visible, medium, higher up and further right.
  FaceZzz m = faceZzzAt(kFaceZzzPeriodMs / 2, 0);
  TEST_ASSERT_EQUAL(1, m.sizeIdx);
  TEST_ASSERT_EQUAL(255, m.opa);
  TEST_ASSERT(m.dy < a.dy);
  TEST_ASSERT(m.dx > a.dx);
  // Near the top: big and fading.
  FaceZzz t = faceZzzAt(kFaceZzzPeriodMs - 100, 0);
  TEST_ASSERT_EQUAL(2, t.sizeIdx);
  TEST_ASSERT(t.opa < 255);
  TEST_ASSERT(t.dy < m.dy);
  // Every value stays in range over two full cycles, for every Z.
  for (uint32_t ms = 0; ms < 2 * kFaceZzzPeriodMs; ms += 37) {
    for (int i = 0; i < kFaceZzzCount; i++) {
      FaceZzz z = faceZzzAt(ms, i);
      TEST_ASSERT(z.opa >= 0 && z.opa <= 255);
      TEST_ASSERT(z.sizeIdx >= 0 && z.sizeIdx <= 2);
      TEST_ASSERT(z.dy <= 0 && z.dy >= -70);
    }
  }
  // Staggered: the three Zs are never all at the same height.
  FaceZzz z0 = faceZzzAt(500, 0), z1 = faceZzzAt(500, 1), z2 = faceZzzAt(500, 2);
  TEST_ASSERT(z0.dy != z1.dy && z1.dy != z2.dy);
  // Out-of-range index is clamped, not undefined.
  FaceZzz lo = faceZzzAt(500, -5), hi = faceZzzAt(500, 99);
  TEST_ASSERT_EQUAL(z0.dy, lo.dy);
  TEST_ASSERT_EQUAL(z2.dy, hi.dy);
}

void test_mood_sad_override(void) {
  FaceParams p = faceParamsFor(ST_THINK, 0, 0, 0, true);   // sad wins over any state
  TEST_ASSERT_EQUAL(FACE_SAD, p.mood);
  // ... including over the new moods.
  TEST_ASSERT_EQUAL(FACE_SAD, faceParamsFor(ST_IDLE, 0, 0, 0, true, true).mood);
  TEST_ASSERT_EQUAL(FACE_SAD, faceParamsFor(ST_IDLE, 0, Face::kSleepyIdleMs, 0, true).mood);
  TEST_ASSERT_EQUAL(FACE_CALM, faceParamsFor(ST_IDLE, 0, 0, 0, false).mood);
}

void test_gaze_by_state(void) {
  // THINK looks up (right first); SPEAK looks down (at you); LISTEN centres.
  FaceParams th = faceParamsFor(ST_THINK, 0, 0, 0);
  FaceParams sp = faceParamsFor(ST_SPEAK, 0, 0, 0);
  FaceParams li = faceParamsFor(ST_LISTEN, 0, 0, 0);
  TEST_ASSERT_EQUAL(3,  th.gazeDx);
  TEST_ASSERT_EQUAL(-2, th.gazeDy);
  TEST_ASSERT_EQUAL(0,  sp.gazeDx);
  TEST_ASSERT_EQUAL(1,  sp.gazeDy);
  TEST_ASSERT_EQUAL(0,  li.gazeDx);
  TEST_ASSERT_EQUAL(0,  li.gazeDy);
}

void test_gaze_idle_rests_centred(void) {
  // (v1.41.0) idle eyes no longer drift (gaze now moves the whole eye).
  for (uint32_t ms = 0; ms < 10000u; ms += 400u) {
    FaceParams a = faceParamsFor(ST_IDLE, ms, 0, 0);
    TEST_ASSERT_EQUAL(0, a.gazeDx);
    TEST_ASSERT_EQUAL(0, a.gazeDy);
  }
}

void test_think_glance_cycle(void) {
  TEST_ASSERT_EQUAL(3,  faceThinkGlanceDx(0));       // up-right
  TEST_ASSERT_EQUAL(3,  faceThinkGlanceDx(1599));
  TEST_ASSERT_EQUAL(0,  faceThinkGlanceDx(1800));    // mid-slide
  TEST_ASSERT_EQUAL(-3, faceThinkGlanceDx(2000));    // up-left
  TEST_ASSERT_EQUAL(-3, faceThinkGlanceDx(3599));
  TEST_ASSERT_EQUAL(0,  faceThinkGlanceDx(3800));    // sliding back
  TEST_ASSERT_EQUAL(3,  faceThinkGlanceDx(kFaceThinkGlanceMs));   // wraps
  for (uint32_t ms = 0; ms < 2 * kFaceThinkGlanceMs; ms += 13u) {
    const int dx = faceThinkGlanceDx(ms);
    TEST_ASSERT(dx >= -3 && dx <= 3);
  }
}

void test_gaze_sad_droops(void) {
  FaceParams p = faceParamsFor(ST_IDLE, 0, 0, 0, true);
  TEST_ASSERT_EQUAL(0, p.gazeDx);
  TEST_ASSERT_EQUAL(2, p.gazeDy);
}

// --- (v1.22.0) skin registry (eyes only) ---

void test_skin_count(void) {
  TEST_ASSERT_EQUAL(1, kFaceSkinCount);
}

void test_skin_names(void) {
  TEST_ASSERT_EQUAL_STRING("eyes", faceSkinName(FACE_SKIN_EYES));
  TEST_ASSERT_EQUAL_STRING("?",     faceSkinName(3));     // defensive
  TEST_ASSERT_EQUAL_STRING("?",     faceSkinName(-1));
}

void test_skin_index_for_name(void) {
  TEST_ASSERT_EQUAL(FACE_SKIN_EYES, faceSkinIndexForName("eyes"));
  TEST_ASSERT_EQUAL(-1,             faceSkinIndexForName("dot"));        // pruned skin
  TEST_ASSERT_EQUAL(-1,             faceSkinIndexForName("tamagotchi")); // pruned skin
  TEST_ASSERT_EQUAL(-1,             faceSkinIndexForName("retro"));      // pruned skin
  TEST_ASSERT_EQUAL(-1,             faceSkinIndexForName(nullptr));
  TEST_ASSERT_EQUAL(-1,             faceSkinIndexForName(""));
}

void test_skin_next_wraps(void) {
  // Only one skin, so next is always EYES (wraps on itself).
  TEST_ASSERT_EQUAL(FACE_SKIN_EYES, faceSkinNextIndex(FACE_SKIN_EYES));
  TEST_ASSERT_EQUAL(FACE_SKIN_EYES, faceSkinNextIndex(99));   // (100)%1 = 0
}

// (v1.37.0) live mood preview
void test_mood_names_round_trip(void) {
  const char* names[] = { "calm","alert","think","talk","sad","happy","surprised","sleepy","angry" };
  for (int i = 0; i < 9; ++i) {
    TEST_ASSERT_EQUAL_INT(i, faceMoodFromName(names[i]));
    TEST_ASSERT_EQUAL_STRING(names[i], faceMoodName(i));
  }
  TEST_ASSERT_EQUAL_INT(FACE_ANGRY, faceMoodFromName("angry"));
  TEST_ASSERT_EQUAL_INT(-1, faceMoodFromName("auto"));
  TEST_ASSERT_EQUAL_INT(-1, faceMoodFromName(nullptr));
  TEST_ASSERT_EQUAL_INT(-1, faceMoodFromName(""));
  TEST_ASSERT_EQUAL_STRING("?", faceMoodName(-1));
  TEST_ASSERT_EQUAL_STRING("?", faceMoodName(9));
}

void test_mood_override_pins_mood(void) {
  FaceParams p = faceParamsFor(ST_IDLE, 1000, 1000, 0, false, false);
  faceApplyMoodOverride(p, FACE_SURPRISED);
  TEST_ASSERT_EQUAL_INT(FACE_SURPRISED, p.mood);
  TEST_ASSERT_EQUAL_INT(45, p.mouthOpenPct);
  TEST_ASSERT_EQUAL_INT(0, p.gazeDx);
  faceApplyMoodOverride(p, FACE_TALK);
  TEST_ASSERT_EQUAL_INT(FACE_TALK, p.mood);
  TEST_ASSERT_EQUAL_INT(55, p.mouthOpenPct);
  const FaceParams before = p;
  faceApplyMoodOverride(p, 99);                 // out of range = no-op
  faceApplyMoodOverride(p, -1);
  TEST_ASSERT_EQUAL_INT(before.mood, p.mood);
  TEST_ASSERT_EQUAL_INT(before.mouthOpenPct, p.mouthOpenPct);
}

// (v1.38.0) kawaii mouth arc geometry
void test_mouth_arc_smile_geometry(void) {
  // chord 104, depth 22 -> R = (52^2 + 22^2) / 44 = 72.45 -> 72
  FaceArcGeom g = faceMouthArc(160, 182, 104, 22, 10, false);
  TEST_ASSERT_EQUAL_INT(72, g.radius);
  TEST_ASSERT_EQUAL_INT(2 * 72 + 10, g.size);
  TEST_ASSERT_EQUAL_INT(160, g.ccx);
  TEST_ASSERT_EQUAL_INT(182 + 22 - 72, g.ccy);       // bottom of the U at y=204
  TEST_ASSERT_EQUAL_INT(160 - g.size / 2, g.x);
  TEST_ASSERT_EQUAL_INT(g.ccy - g.size / 2, g.y);
  TEST_ASSERT_TRUE(g.a0 < 90 && g.a1 > 90);           // centred on the bottom
  TEST_ASSERT_EQUAL_INT(180, g.a0 + g.a1);            // symmetric
  TEST_ASSERT_INT_WITHIN(1, 46, 90 - g.a0);           // asin(52/72.45) = 45.9 deg
}

void test_mouth_arc_frown_and_clamps(void) {
  FaceArcGeom f = faceMouthArc(160, 186, 80, 18, 10, true);
  TEST_ASSERT_EQUAL_INT(540, f.a0 + f.a1);            // centred on 270 (the top)
  TEST_ASSERT_EQUAL_INT(186 + f.radius, f.ccy);       // crown at the top edge
  // depth clamps to a semicircle (chord/2) and to >= 2; chord >= 4; thick >= 1
  FaceArcGeom semi = faceMouthArc(100, 100, 40, 500, 6, false);
  TEST_ASSERT_EQUAL_INT(20, semi.radius);
  TEST_ASSERT_EQUAL_INT(0, semi.a0);
  TEST_ASSERT_EQUAL_INT(180, semi.a1);
  FaceArcGeom tiny = faceMouthArc(100, 100, 0, 0, 0, false);
  TEST_ASSERT(tiny.radius >= 2 && tiny.size >= 1);
  TEST_ASSERT(tiny.a0 >= 0 && tiny.a1 <= 180);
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
  RUN_TEST(test_mood_happy_after_reply);
  RUN_TEST(test_mood_surprise_window);
  RUN_TEST(test_mood_sleepy_after_long_idle);
  RUN_TEST(test_mood_sad_override);
  RUN_TEST(test_gaze_by_state);
  RUN_TEST(test_gaze_idle_rests_centred);
  RUN_TEST(test_think_glance_cycle);
  RUN_TEST(test_gaze_sad_droops);
  RUN_TEST(test_skin_names);
  RUN_TEST(test_skin_index_for_name);
  RUN_TEST(test_skin_next_wraps);
  RUN_TEST(test_skin_count);
  RUN_TEST(test_mood_names_round_trip);
  RUN_TEST(test_mood_override_pins_mood);
  RUN_TEST(test_mouth_arc_smile_geometry);
  RUN_TEST(test_mouth_arc_frown_and_clamps);
  RUN_TEST(test_zzz_rise_grow_fade);
  return UNITY_END();
}