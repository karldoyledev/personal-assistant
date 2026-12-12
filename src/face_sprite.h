#pragma once
#include <cstdint>
#include "face.h"   // FaceParams, FaceMood (pure, host-testable)

// =====================================================================
//  face_sprite.{h,cpp} — the EYES face's sprite art + renderer (v1.26.0).
//
//  The face look is the "robot personal assistant" of docs/face.png: two
//  FLAT, solid glowing discs (one saturated cyan — no radial gradient, no
//  pupil, no specular glint) with the sprite *animation* kept (eyelid for
//  blink / THINK squint / SAD droop, per-mood squash/width). It is a PURE,
//  Arduino/LVGL-free renderer that only writes into a caller-supplied
//  buffer (so it runs on a PC under `pio test`, dev rule 1.6, and the
//  ASan/UBSan gate).
//
//  Two functions:
//    - poseFor() = the frame "picker": FaceParams + eye geometry -> the
//      concrete pose that mood/blink/gaze/amplitude should render. The
//      pupil/gaze fields are still produced for API stability and the
//      repaint key, but the v1.26.0 painter draws a plain disc. v1.27.0
//      adds `eyeStyle = 1` for the HAPPY "^^" arch (closed happy eyes).
//    - render()  = the painter: fills buf with the two eyes for a pose.
//
//  Buffer contract (dev rule 1.6, buffer-boundary gate): render() writes
//  ONLY inside [0,bufW)x[0,bufH). The caller owns `buf`, which must hold
//  at least bufW*bufH uint16_t pixels.
// =====================================================================
namespace FaceSprite {

// The pixel-layout of a single pose. Iris centres are absolute canvas px;
// every other geometry is scaled from `irisR`.
struct Params {
  int   cxL, cyL;      // left eye centre (px)
  int   cxR, cyR;      // right eye centre (px)
  int   irisR;         // iris radius (px) — everything else derives from it
  int   openPct;       // eyelid openness  0..100  (100 = wide open)
  int   pupilPct;      // pupil radius as % of irisR
  int   squash;        // vertical iris squash %  (100 = round, 70 squint, 125 wide)
  int   gazeX, gazeY;  // pupil centre offset (px), clamped inside the iris
  int   eyeStyle;      // 0 = flat glow disc · 1 = happy "^^" arch · 2 = asleep "‿" (v1.41.0)
  // (v1.29.0) eyebrows — drawn above each eye so expressions (angry / sad /
  // surprised / happy) are driven by brow height, slant and curve.
  int   browLift;      // px the brow sits above the eye top (0 = on the eye)
  int   browSlant;     // -100..100  + = inner brow lower (angry), - = inner brow up (sad)
  int   browCurve;     // -100..100  + = arch up at the middle (cheerful), - = frown curve
  int   browThick;     // brow line thickness in px
  bool  browEnable;    // false = no eyebrows at all
  // (v1.33.0) eyelid direction — 0 = cover from the top (default, sleepy),
  // 1 = cover from the bottom (thinking / looking up).
  int   lidDir = 0;
  // (v1.41.1) quizzical brows: px the brow on the side the eyes look toward
  // rises (and arches more); the other brow drops by half and flattens.
  // 0 = symmetric brows (every mood except THINK).
  int   browAsym = 0;
};

// The frame picker: turn the pure face state into a concrete pose. Pure +
// deterministic, so it is trivially host-testable.
//   cxL/cyL & cxR/cyR — the two eye-socket centres in the render buffer.
//   irisR             — the base iris radius in px (>= 4).
Params poseFor(const FaceParams& p,
               int cxL, int cyL, int cxR, int cyR, int irisR);

// The painter: draw the two flat glow discs for `pose` into `buf`. The
// whole buffer is cleared black, then the eyes are painted; out-of-range
// eye geometry is clamped, so render() never writes outside the buffer.
void render(uint16_t* buf, int bufW, int bufH, const Params& pose);

// --- runtime design overrides ---
// Defaults match the shipped v1.27.1 kawaii look; a loaded face preset can
// retune eye colour, soft rim, arch peak/thick without rebuilding.
struct Design {
  uint8_t eyeR, eyeG, eyeB;   // flat disc fill colour (44, 236, 250)
  float   softRim;            // AA / glow edge width (0.24)
  float   archPeak;           // arch parabola height (0.80)
  float   archThick;          // arch band thickness (0.55)
  // (v1.29.0) eyebrow defaults — a loaded face preset can retune these.
  int     browLift;           // px the brow sits above the eye top (8)
  int     browSlant;          // -100..100, + = inner brow lower (angry) (0)
  int     browCurve;          // -100..100, + = arch up at middle (12)
  int     browThick;          // brow line thickness px (6)
  bool    browEnable;         // false = no eyebrows (true)
  // (v1.38.0) screen background behind the eyes (deep navy, face_and_mouth.png).
  // render() clears to it and the soft eye rim fades into it.
  uint8_t bgR = 27, bgG = 37, bgB = 89;
};
void setDesign(const Design& d);
const Design& design();

}  // namespace FaceSprite