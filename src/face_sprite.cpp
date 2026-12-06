#include "face_sprite.h"
#include <cmath>

// =====================================================================
//  face_sprite.cpp — the EYES sprite art + painter (v1.26.0).
//  Integer/clamped where the shape math allows; float only inside the
//  per-pixel edge anti-aliasing (ESP32-S3 has an FPU; this is
//  deterministic on a PC too, so the host canary/pose tests pass exact
//  outputs).
//
//  The v1.26.0/1.27.0 eye look is the "robot personal assistant" face shown in
//  docs/face.png: two FLAT, solid glowing discs (one saturated cyan, no
//  radial gradient, no pupil, no specular glint) on a black screen. All
//  the sprite *animation* survives — the eyelid for blink / THINK squint
//  / SAD droop, the per-mood vertical squash, and the mood widths — only
//  the glossy shading was stripped. v1.27.0 adds the kawaii-expression
//  moods: HAPPY draws the closed "^^" arch (eyeStyle 1), SURPRISED is a
//  very wide/tall disc, SLEEPY is a heavy drooping lid, and the disc rim
//  is softer (a gentle glow edge).
// =====================================================================

namespace FaceSprite {

namespace {
int clamp(int v, int lo, int hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}
}  // namespace

Params poseFor(const FaceParams& p,
               int cxL, int cyL, int cxR, int cyR, int irisR) {
  Params g;
  g.cxL = cxL;
  g.cyL = cyL;
  g.cxR = cxR;
  g.cyR = cyR;
  g.irisR = irisR < 4 ? 4 : irisR;
  g.openPct = clamp(p.eyeOpenPct, 0, 100);
  g.squash  = 100;
  g.pupilPct = 38;
  g.eyeStyle = 0;

  int gx = p.gazeDx, gy = p.gazeDy;

  switch (p.mood) {
    case FACE_ALERT:                     // listening: wide eyes, big pupil, centred
      g.squash = 125;  g.pupilPct = 50;  gx = 0;  gy = 0;
      break;
    case FACE_THINK:                     // thinking: half-lid squint, small pupil, up-right
      if (g.openPct > 62) g.openPct = 62;
      g.squash = 70;   g.pupilPct = 30;
      break;
    case FACE_TALK: {                    // talking: eyes open wider with the voice
      const int mo = clamp(p.mouthOpenPct, 0, 100);
      int o = 72 + mo * 28 / 100;  if (o > 100) o = 100;
      g.openPct = o;
      g.squash = 104;  g.pupilPct = 40;
      break;
    }
    case FACE_SAD:                       // sad: heavy lids, drooped, pupil down
      g.openPct = g.openPct * 55 / 100;
      g.squash = 70;   g.pupilPct = 34;
      break;
    case FACE_HAPPY:                     // (v1.27.0) delighted "^^" closed eyes
      g.eyeStyle = 1;                    // the painter draws an upward-curving arch
      g.openPct = 100;  g.squash = 45;  g.pupilPct = 0;
      gx = 0;  gy = 0;
      break;
    case FACE_SURPRISED:                 // (v1.27.0) "whoa!" - extra wide + tall
      g.openPct = 100;  g.squash = 128;  g.pupilPct = 55;
      gx = 0;  gy = 0;
      break;
    case FACE_SLEEPY:                    // (v1.27.0) napping: heavy droopy lids
      if (g.openPct > 32) g.openPct = 32;
      g.squash = 96;   g.pupilPct = 36;
      break;
    default:                             // CALM: round + pleasant, slight tall
      g.squash = 102;  g.pupilPct = 38;
      break;
  }

  // Gaze → pupil offset (px), clamped so the pupil stays inside the iris.
  const int step = g.irisR / 5;            // 1 gaze unit ≈ 20% of the iris radius
  const int maxOff = (g.irisR * 55) / 100;
  long xo = (long)gx * step, yo = (long)gy * step;
  if (xo >  maxOff) xo =  maxOff;
  if (xo < -maxOff) xo = -maxOff;
  if (yo >  maxOff) yo =  maxOff;
  if (yo < -maxOff) yo = -maxOff;
  g.gazeX = (int)xo;
  g.gazeY = (int)yo;
  return g;
}

static inline uint16_t rgb565(int r, int g, int b) {
  return (uint16_t)((((r >> 3) & 0x1F) << 11) | (((g >> 2) & 0x3F) << 5) | (b >> 3));
}

static void drawEye(uint16_t* buf, int W, int H, int cx, int cy, const Params& g) {
  const int irisR = g.irisR;
  int ky = (irisR * g.squash) / 100;  if (ky < 3) ky = 3;

  // Local bounding box, clamped to the buffer (the boundary-safety contract).
  int x0 = cx - irisR - 1,  x1 = cx + irisR + 1;
  int y0 = cy - ky  - 1,    y1 = cy + ky  + 1;
  if (x0 < 0) x0 = 0;
  if (x1 >= W) x1 = W - 1;
  if (y0 < 0) y0 = 0;
  if (y1 >= H) y1 = H - 1;

  const float invX = 1.0f / (float)irisR;
  const float invY = 1.0f / (float)ky;
  // (v1.27.0) a softer AA rim = the "glow" edge of the flat discs (kawaii).
  const float soft = 0.24f;              // flat-edge AA width (normalised)

  // The eye is a FLAT glowing disc: one solid colour, no radial gradient,
  // no pupil, no glint — the plain "robot assistant" look of docs/face.png
  // (two round lights on a dark screen). Colour tuned to the reference
  // photo's eye (~46,241,250, measured). `pupilPct` / `gazeX` / `gazeY`
  // stay in the pose API for the frame picker but are not drawn.
  const int er = 44, eg = 236, eb = 250;

  // Eyelid: the top `coveredFrom`-fraction of the eye is painted black.
  // Skipped for the HAPPY arch (it is a *closed* eye expression).
  const float coveredFrom = (100 - g.openPct) / 100.0f;
  const float lidY = cy - ky + 2.0f * (float)ky * coveredFrom;
  const bool happyArch = (g.eyeStyle == 1);

  for (int py = y0; py <= y1; ++py) {
    const float ny = (py - cy) * invY;
    const uint32_t row = (uint32_t)py * (uint32_t)W;
    for (int px = x0; px <= x1; ++px) {
      const float nx = (px - cx) * invX;
      const float e  = nx * nx + ny * ny;

      float covIris = 1.0f - (e - 1.0f) / soft;      // AA at the disc edge
      if (covIris <= 0.001f) continue;
      if (covIris > 1.0f) covIris = 1.0f;

      if (happyArch) {
        // (v1.27.0) HAPPY "^^": a thick upward-curving arch at the top of the
        // socket (like closed smiling eyes "⌒ ⌒"). `top` is a parabola that
        // peaks above the centre and sweeps down to the sides.
        const float fx = (px - cx) * invX;          // -1..1 across the eye
        if (fx < -1.0f || fx > 1.0f) continue;
        const float f = fx * fx;                    // 0..1, symmetric
        const float top = (float)cy - 0.80f * (float)ky * (1.0f - f);
        const float bot = top + 0.55f * (float)ky;
        if ((float)py < top || (float)py > bot) continue;
        buf[row + (uint32_t)px] = rgb565(er, eg, eb);   // flat fill
        continue;
      }

      if ((float)py < lidY) continue;                // covered by the eyelid

      // Flat fill; only the soft rim fades toward the black screen.
      float r = er * covIris, g2 = eg * covIris, b = eb * covIris;
      buf[row + (uint32_t)px] = rgb565((int)r, (int)g2, (int)b);
    }
  }
}

void render(uint16_t* buf, int bufW, int bufH, const Params& pose) {
  if (!buf || bufW <= 0 || bufH <= 0) return;
  // Clear the whole buffer black (flat glow discs on a black canvas).
  for (int i = 0; i < bufW * bufH; ++i) buf[i] = 0;
  drawEye(buf, bufW, bufH, pose.cxL, pose.cyL, pose);
  drawEye(buf, bufW, bufH, pose.cxR, pose.cyR, pose);
}

}  // namespace FaceSprite