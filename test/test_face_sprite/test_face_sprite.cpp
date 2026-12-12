// Host unit tests for src/face_sprite.{h,cpp} (the v1.26.0 pure EYES flat
// glow-disc art + renderer, ROADMAP-face.md). Dev rule 1.6: Arduino-free so
// it runs under `pio test -e native` and the `native_san` sanitizer gate.
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include "face.h"
#include "../../src/face_sprite.cpp"   // definitions (dev rule 1.6: host-TU pattern)

// Build a FaceParams by hand (the pure frame picker only reads these fields).
static FaceParams mk(FaceMood mood, int open, int gazeDx, int gazeDy, int mouth,
                     int breathe = 26) {
  FaceParams p;
  p.eyeOpenPct  = open;
  p.mouthOpenPct = mouth;
  p.thinkPct    = 0;
  p.listening   = (mood == FACE_ALERT);
  p.accent      = { 90, 220, 120 };
  p.breathePct  = breathe;
  p.mood        = mood;
  p.gazeDx      = gazeDx;
  p.gazeDy      = gazeDy;
  return p;
}

void setUp(void) {}
void tearDown(void) {}

// --- poseFor() frame-picker mapping --------------------------------------

void test_pose_calm_round(void) {
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_CALM, 100, 0, 0, 8), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(100, g.openPct);
  TEST_ASSERT_EQUAL_INT(160, g.squash);   // (v1.38.0) tall kawaii oval, docs/face_and_mouth.png
  TEST_ASSERT_EQUAL_INT(38,  g.pupilPct);
  TEST_ASSERT_EQUAL_INT(0,   g.eyeStyle);   // (v1.27.0) flat discs by default
  TEST_ASSERT_EQUAL_INT(10,  g.cxL);
  TEST_ASSERT_EQUAL_INT(16,  g.irisR);
}

void test_pose_alert_wide_big_pupil(void) {
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_ALERT, 100, 3, 3, 16), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(168, g.squash);       // a touch taller than calm
  TEST_ASSERT_EQUAL_INT(50,  g.pupilPct);     // big pupil
  TEST_ASSERT_EQUAL_INT(0,   g.gazeX);        // centred while listening
  TEST_ASSERT_EQUAL_INT(0,   g.gazeY);
}

void test_pose_think_squints(void) {
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_THINK, 100, 2, -2, 8), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(150, g.squash);
  TEST_ASSERT_EQUAL_INT(98, g.openPct);       // tiny sliver covered (2%)
  TEST_ASSERT_EQUAL_INT(1, g.lidDir);         // cover from the BOTTOM (thinking)
  TEST_ASSERT(g.gazeX > 0 && g.gazeY < 0);    // looks up-right
  TEST_ASSERT_TRUE(g.browEnable);             // (v1.41.1) quizzical brows on
  TEST_ASSERT(g.browAsym > 0);                // one brow raised
}

void test_pose_talk_opens_with_amp(void) {
  FaceSprite::Params quiet = FaceSprite::poseFor(mk(FACE_TALK, 100, 0, 1, 0),   10, 20, 50, 20, 16);
  FaceSprite::Params loud  = FaceSprite::poseFor(mk(FACE_TALK, 100, 0, 1, 100), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(72, quiet.openPct);
  TEST_ASSERT_EQUAL_INT(100, loud.openPct);
  TEST_ASSERT(loud.openPct > quiet.openPct);  // mouth amplitude → eyes open wider
}

void test_pose_sad_droops(void) {
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_SAD, 100, 0, 2, 8), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(130, g.squash);
  TEST_ASSERT(g.openPct < 100);               // heavy lids
  TEST_ASSERT(g.gazeY > 0);                   // pupil droops down
}

void test_pose_gaze_clamped_inside_iris(void) {
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_CALM, 100, 3, 3, 8), 30, 30, 70, 30, 16);
  const int maxOff = (16 * 80) / 100;         // 12 (v1.41.1)
  TEST_ASSERT(g.gazeX >= -maxOff && g.gazeX <= maxOff);
  TEST_ASSERT(g.gazeY >= -maxOff && g.gazeY <= maxOff);
}

// --- (v1.27.0) kawaii-expression pose mappings -----------------------------

void test_pose_happy_uses_arch(void) {
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_HAPPY, 100, 2, -2, 20), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(1,   g.eyeStyle);     // closed "^^" arch
  TEST_ASSERT_EQUAL_INT(100, g.squash);       // ky = irisR: chunky "^^"
  TEST_ASSERT_EQUAL_INT(0,   g.gazeX);        // centred
  TEST_ASSERT_EQUAL_INT(0,   g.gazeY);
}

void test_pose_angry_brows(void) {
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_ANGRY, 100, 0, 0, 8), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(100, g.openPct);
  TEST_ASSERT(g.browSlant > 0);       // inner brows slant down -> angry
  TEST_ASSERT_EQUAL_INT(8, g.browThick);  // thicker, more intense brows
  TEST_ASSERT_TRUE(g.browEnable);
}

void test_pose_surprised_wide_and_centred(void) {
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_SURPRISED, 100, 3, 3, 45), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(145, g.squash);       // rounder than calm
  TEST_ASSERT_EQUAL_INT(100, g.openPct);      // fully open
  TEST_ASSERT_EQUAL_INT(0,   g.gazeX);        // a big stare, centred
  TEST_ASSERT_EQUAL_INT(0,   g.gazeY);
  TEST_ASSERT_EQUAL_INT(0,   g.eyeStyle);     // still a flat disc (just bigger)
}

void test_pose_sleepy_heavy_lids(void) {
  // (v1.41.0) asleep = closed, gently curved "‿" eyes, centred — not droopy.
  FaceSprite::Params g = FaceSprite::poseFor(mk(FACE_SLEEPY, 100, 0, 1, 6), 10, 20, 50, 20, 16);
  TEST_ASSERT_EQUAL_INT(2, g.eyeStyle);
  TEST_ASSERT_EQUAL_INT(0, g.gazeX);
  TEST_ASSERT_EQUAL_INT(0, g.gazeY);
  TEST_ASSERT(g.browCurve > 0);               // relaxed arch, not flat + heavy
}

// --- render() painter + buffer-boundary canary ---------------------------

void test_render_does_not_overflow(void) {
  const int W = 80, H = 60, PAD = 16;
  // A big-enough arena: the logical buffer + trailing pad to catch overruns.
  uint16_t* mem = new uint16_t[W * H + PAD];
  for (int i = 0; i < W * H + PAD; ++i) mem[i] = 0xCAFE;

  // A pose pushed hard into the corner → the painter MUST clamp, never write
  // negative indices or past W*H.
  FaceSprite::Params pose;
  pose.cxL = 2;   pose.cyL = 2;
  pose.cxR = 4;   pose.cyR = 2;
  pose.irisR   = 40;     // much bigger than the room to the top/left
  pose.openPct = 100;
  pose.pupilPct = 40;
  pose.squash  = 100;
  pose.gazeX = 0; pose.gazeY = 0;
  pose.eyeStyle = 0;
  pose.browLift = 8;  pose.browSlant = 0;  pose.browCurve = 12;
  pose.browThick = 6; pose.browEnable = true;

  FaceSprite::render(mem, W, H, pose);

  // Pad after the logical buffer must be untouched by the renderer.
  for (int i = W * H; i < W * H + PAD; ++i)
    TEST_ASSERT_EQUAL_UINT16(0xCAFE, mem[i]);

  // (v1.27.0) the happy "^^" arch painter must also respect the boundary.
  pose.eyeStyle = 1;
  FaceSprite::render(mem, W, H, pose);
  for (int i = W * H; i < W * H + PAD; ++i)
    TEST_ASSERT_EQUAL_UINT16(0xCAFE, mem[i]);

  delete[] mem;
}

// The render tests below check the painter MECHANICS against the legacy
// cyan-on-black design (exact values they were written for); the v1.38.0
// navy/mint default has its own test.
static void useLegacyDesign(void) {
  FaceSprite::Design d = FaceSprite::design();
  d.eyeR = 44; d.eyeG = 236; d.eyeB = 250;
  d.softRim = 0.24f; d.archPeak = 0.80f; d.archThick = 0.55f;
  d.bgR = 0; d.bgG = 0; d.bgB = 0;
  FaceSprite::setDesign(d);
}

// Decode an RGB565 little-endian pixel (LV_COLOR_DEPTH 16, no byte swap).
static void px565(uint16_t v, int& r, int& g, int& b) {
  r = (v >> 11) & 0x1F;   r <<= 3;
  g = (v >> 5)  & 0x3F;   g <<= 2;
  b = v & 0x1F;           b <<= 3;
}

void test_render_flat_discs_no_pupil(void) {
  useLegacyDesign();
  const int W = 80, H = 70;
  uint16_t* buf = new uint16_t[W * H];

  FaceSprite::Params pose;
  pose.cxL = 20;  pose.cyL = 35;
  pose.cxR = 60;  pose.cyR = 35;
  pose.irisR   = 16;
  pose.openPct = 100;
  pose.pupilPct = 40;      // pose field kept for the API; renderer ignores it
  pose.squash  = 100;
  pose.gazeX = 0; pose.gazeY = 0;
  pose.eyeStyle = 0;
  pose.browLift = 8;  pose.browSlant = 0;  pose.browCurve = 12;
  pose.browThick = 6; pose.browEnable = true;

  FaceSprite::render(buf, W, H, pose);

  int r, g, b, b2;
  // Eye centre -> flat saturated cyan (NOT a dark pupil).
  px565(buf[35 * W + 20], r, g, b);
  TEST_ASSERT(b > 200 && g > 180);      // saturated cyan
  TEST_ASSERT(r > 25 && r < 60);        // bright, but not white (no glint)

  // Top of the same eye, well inside the disc -> the SAME flat value
  // (no radial gradient, no pupil, no specular glint).
  px565(buf[(35 - 10) * W + 20], r, g, b2);
  TEST_ASSERT(abs(b - b2) <= 8);        // flat fill, not a gradient

  // A pupil-sized spot just below the centre is NOT darker: no pupil.
  px565(buf[37 * W + 20], r, g, b);
  TEST_ASSERT(b > 200);

  // Outside the eye -> still the black screen.
  TEST_ASSERT_EQUAL_UINT16(0, buf[35 * W + 2]);
  TEST_ASSERT_EQUAL_UINT16(0, buf[62 * W + 20]);

  // Eyelid: with the lid down (openPct=20), the covered top is black while
  // the sliver below lidY still glows.
  pose.openPct = 20;
  FaceSprite::render(buf, W, H, pose);
  TEST_ASSERT_EQUAL_UINT16(0, buf[(35 - 12) * W + 20]);   // under the lid
  TEST_ASSERT_EQUAL_UINT16(0, buf[(35 - 10) * W + 20]);   // more lid

  delete[] buf;
}

// (v1.27.0) the HAPPY "^^" arch: a thick upward-curving slit at the top of
// the socket — lit cyan on the arch, black below it (a *closed* eye cheer).
void test_render_happy_arch(void) {
  useLegacyDesign();
  const int W = 80, H = 70;
  uint16_t* buf = new uint16_t[W * H];

  FaceSprite::Params pose;
  pose.cxL = 20;  pose.cyL = 35;
  pose.cxR = 60;  pose.cyR = 35;
  pose.irisR   = 16;
  pose.openPct = 100;
  pose.pupilPct = 0;
  pose.squash  = 45;                 // ky = 16*45/100 = 7
  pose.gazeX = 0; pose.gazeY = 0;
  pose.eyeStyle = 1;
  pose.browLift = 8;  pose.browSlant = 0;  pose.browCurve = 12;
  pose.browThick = 6; pose.browEnable = true;

  FaceSprite::render(buf, W, H, pose);

  int r, g, b;
  // On the arch at the eye centre: top = cy - 0.80*ky = 29.4, bottom = 33.25,
  // so row 31 is inside the arch and must be flat cyan.
  px565(buf[31 * W + 20], r, g, b);
  TEST_ASSERT(b > 200 && g > 180);              // saturated cyan arch
  // Above the arch -> black (no eyelid sliver for the closed happy eye).
  TEST_ASSERT_EQUAL_UINT16(0, buf[24 * W + 20]);
  // The socket centre (row 35) is BELOW the arch -> black (a "^^", not a disc).
  TEST_ASSERT_EQUAL_UINT16(0, buf[35 * W + 20]);
  // Far outside the eye -> black.
  TEST_ASSERT_EQUAL_UINT16(0, buf[35 * W + 2]);

  delete[] buf;
}

// (v1.38.0) the kawaii default: mint eye on a deep-navy background, and the
// soft rim blends INTO the navy (not to black).
void test_render_kawaii_navy_mint(void) {
  FaceSprite::Design d = FaceSprite::design();
  d.eyeR = 166; d.eyeG = 221; d.eyeB = 211;
  d.bgR = 27;   d.bgG = 37;   d.bgB = 89;
  d.softRim = 0.10f;
  FaceSprite::setDesign(d);
  const int W = 80, H = 70;
  uint16_t* buf = new uint16_t[W * H];
  FaceSprite::Params pose = FaceSprite::poseFor(mk(FACE_CALM, 100, 0, 0, 8), 20, 35, 60, 35, 14);
  FaceSprite::render(buf, W, H, pose);
  int r, g, b;
  px565(buf[35 * W + 20], r, g, b);                   // eye centre -> mint
  TEST_ASSERT(r > 150 && g > 205 && b > 195);
  px565(buf[35 * W + 40], r, g, b);                   // between the eyes -> navy
  TEST_ASSERT(r < 40 && g < 48 && b > 80 && b < 100);
  // ky = 14*160/100 = 22: the eye is tall — lit 18 px above the centre,
  // navy 18 px to the side (half-width is only 14).
  px565(buf[(35 - 18) * W + 20], r, g, b);
  TEST_ASSERT(g > 200);
  px565(buf[35 * W + 20 + 18], r, g, b);
  TEST_ASSERT(g < 48);
  delete[] buf;
}

// (v1.38.0 fix) THINK's bottom lid covers only a small strip at the BOTTOM:
// the eye centre and top stay lit (it used to hide ~98% of the eye).
void test_render_think_bottom_lid(void) {
  useLegacyDesign();
  const int W = 80, H = 70;
  uint16_t* buf = new uint16_t[W * H];
  FaceSprite::Params pose = FaceSprite::poseFor(mk(FACE_THINK, 100, 2, -2, 8), 20, 35, 60, 35, 14);
  pose.openPct = 80;                                   // 20% from the bottom, easy to probe
  FaceSprite::render(buf, W, H, pose);
  const int ky = 14 * pose.squash / 100;              // 21
  int r, g, b;
  px565(buf[35 * W + 20], r, g, b);            TEST_ASSERT(b > 200);   // centre lit
  px565(buf[(35 - ky + 4) * W + 20], r, g, b); TEST_ASSERT(b > 200);   // near the top lit
  TEST_ASSERT_EQUAL_UINT16(0, buf[(35 + ky - 3) * W + 20]);            // bottom strip covered
  delete[] buf;
}

// Canary (ROADMAP-hardening B3): the test above only pushes into the top-left
// corner. Walk every eye style across all edges, with a guard on both sides.
void test_canary_render_all_edges(void) {
  const int W = 40, H = 30;
  for (int style = 0; style <= 2; style++)
    for (int x = -30; x <= W + 30; x += 10)
      for (int y = -30; y <= H + 30; y += 10) {
        FaceSprite::Params p;
        p.cxL = x;  p.cyL = y;  p.cxR = W - x;  p.cyR = H - y;
        p.irisR = 18;  p.openPct = 100;  p.pupilPct = 40;  p.squash = 145;
        p.gazeX = 9;   p.gazeY = -9;     p.eyeStyle = style;
        p.browLift = 8;  p.browSlant = 100;  p.browCurve = 100;
        p.browThick = 9; p.browEnable = true;
        CanaryBuf b((size_t)(W * H) * sizeof(uint16_t));
        FaceSprite::render(b.u16(), W, H, p);
        TEST_ASSERT_TRUE(b.intact());
      }
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_pose_calm_round);
  RUN_TEST(test_pose_alert_wide_big_pupil);
  RUN_TEST(test_pose_think_squints);
  RUN_TEST(test_pose_talk_opens_with_amp);
  RUN_TEST(test_pose_sad_droops);
  RUN_TEST(test_pose_gaze_clamped_inside_iris);
  RUN_TEST(test_pose_happy_uses_arch);
  RUN_TEST(test_pose_angry_brows);
  RUN_TEST(test_pose_surprised_wide_and_centred);
  RUN_TEST(test_pose_sleepy_heavy_lids);
  RUN_TEST(test_render_does_not_overflow);
  RUN_TEST(test_render_flat_discs_no_pupil);
  RUN_TEST(test_render_happy_arch);
  RUN_TEST(test_render_kawaii_navy_mint);
  RUN_TEST(test_render_think_bottom_lid);
  RUN_TEST(test_canary_render_all_edges);
  return UNITY_END();
}