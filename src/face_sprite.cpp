#include "face_sprite.h"
#include <cmath>

// =====================================================================
//  face_sprite.cpp — the EYES sprite art + painter (v1.25.0).
//  Integer/clamped where the shape math allows; float only inside the
//  per-pixel shading (ESP32-S3 has an FPU; this is deterministic on a PC
//  too, so the host canary/pose tests pass exact outputs).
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
  const float soft = 0.10f;              // iris-edge AA width (normalised)

  const float pupilR  = irisR * (g.pupilPct) / 100.0f;
  const float glintR  = irisR * 0.11f;
  const int   glx = cx - (int)(irisR * 0.34f);
  const int   gly = cy - (int)(ky     * 0.40f);

  // Gradient stops: deep navy at the rim → bright cyan centre.
  const int dr = 26,  dg = 72,  db = 158;
  const int br = 132, bgr = 214, bb = 255;
  // Pupil (near-black blue), glint (near-white).
  const int prr = 8, prg = 20, prb = 62;
  const int grr = 236, grg = 250, grb = 255;

  // Eyelid: the top `coveredFrom`-fraction of the eye is painted black.
  const float coveredFrom = (100 - g.openPct) / 100.0f;
  const float lidY = cy - ky + 2.0f * (float)ky * coveredFrom;

  for (int py = y0; py <= y1; ++py) {
    const float ny = (py - cy) * invY;
    const uint32_t row = (uint32_t)py * (uint32_t)W;
    for (int px = x0; px <= x1; ++px) {
      const float nx = (px - cx) * invX;
      const float e  = nx * nx + ny * ny;

      float covIris = 1.0f - (e - 1.0f) / soft;      // AA at the iris edge
      if (covIris <= 0.001f) continue;
      if (covIris > 1.0f) covIris = 1.0f;

      if ((float)py < lidY) continue;                // covered by the eyelid

      float t = e < 1.0f ? e : 1.0f;                 // 0 centre → 1 rim
      float f = 1.0f - t;  if (f < 0) f = 0;  if (f > 1) f = 1;
      float r = dr + (br  - dr)  * f;
      float g2 = dg + (bgr - dg) * f;
      float b = db + (bb  - db)  * f;

      const float pdx = px - (cx + g.gazeX);
      const float pdy = py - (cy + g.gazeY);
      float puCov = (pupilR - std::sqrt(pdx * pdx + pdy * pdy)) / 1.5f;
      if (puCov > 0) {
        if (puCov > 1) puCov = 1;
        r = r * (1 - puCov) + prr * puCov;
        g2 = g2 * (1 - puCov) + prg * puCov;
        b = b * (1 - puCov) + prb * puCov;
      }

      const float gdx = px - glx, gdy = py - gly;
      float glCov = (glintR - std::sqrt(gdx * gdx + gdy * gdy)) / 1.2f;
      if (glCov > 0) {
        if (glCov > 1) glCov = 1;
        r = r * (1 - glCov) + grr * glCov;
        g2 = g2 * (1 - glCov) + grg * glCov;
        b = b * (1 - glCov) + grb * glCov;
      }

      // Composite the opaque-ish shape over the black background.
      r *= covIris;  g2 *= covIris;  b *= covIris;
      buf[row + (uint32_t)px] = rgb565((int)r, (int)g2, (int)b);
    }
  }
}

void render(uint16_t* buf, int bufW, int bufH, const Params& pose) {
  if (!buf || bufW <= 0 || bufH <= 0) return;
  // Clear the whole buffer black (opaque iris on a black canvas).
  for (int i = 0; i < bufW * bufH; ++i) buf[i] = 0;
  drawEye(buf, bufW, bufH, pose.cxL, pose.cyL, pose);
  drawEye(buf, bufW, bufH, pose.cxR, pose.cyR, pose);
}

}  // namespace FaceSprite