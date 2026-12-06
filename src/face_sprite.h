#pragma once
#include <cstdint>
#include "face.h"   // FaceParams, FaceMood (pure, host-testable)

// =====================================================================
//  face_sprite.{h,cpp} — the EYES face's sprite art + renderer (v1.25.0).
//
//  The user asked for "sprite-level animation" for the face — proper
//  characters with defined pupils, shading and per-mood frames — not the
//  flat neon discs of v1.24.0. This module is that art, as a PURE,
//  Arduino/LVGL-free renderer that only writes into a caller-supplied
//  buffer (so it runs on a PC under `pio test`, dev rule 1.6, and the
//  ASan/UBSan gate).
//
//  Two glossy, Anki/Vector-style eyes are painted into a caller RGB565
//  buffer: a radial-gradient iris (deep navy at the edge → bright cyan at
//  the centre), a defined dark pupil that tracks the gaze, a white
//  specular glint, and an eyelid that closes for blink / squint (THINK) /
//  droop (SAD).
//
//  Two functions:
//    - poseFor() = the frame "picker": FaceParams + eye geometry -> the
//      concrete pose that mood/blink/gaze/amplitude should render.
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
};

// The frame picker: turn the pure face state into a concrete pose. Pure +
// deterministic, so it is trivially host-testable.
//   cxL/cyL & cxR/cyR — the two eye-socket centres in the render buffer.
//   irisR             — the base iris radius in px (>= 4).
Params poseFor(const FaceParams& p,
               int cxL, int cyL, int cxR, int cyR, int irisR);

// The painter: draw the two glossy eyes for `pose` into `buf`. The whole
// buffer is cleared black, then the eyes are painted; out-of-range eye
// geometry is clamped, so render() never writes outside the buffer.
void render(uint16_t* buf, int bufW, int bufH, const Params& pose);

}  // namespace FaceSprite