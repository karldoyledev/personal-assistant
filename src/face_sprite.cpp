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

// Runtime design overrides — defaults match the shipped v1.27.1 kawaii look.
// A loaded face preset can retune these via setDesign().
// (v1.38.0) kawaii redesign after docs/face_and_mouth.png: mint eyes on navy.
Design g_design = { 166, 221, 211,  // eyeR, eyeG, eyeB — mint
                    0.10f,          // softRim — crisp flat edge, light AA only
                    0.70f,          // archPeak
                    0.42f,          // archThick
                    8,              // browLift   — px the brow sits above the eye
                    0,              // browSlant  — 0 neutral, + = inner lower (angry)
                    12,             // browCurve  — + = arch up at the middle
                    6,              // browThick  — px
                    false,          // browEnable
                    27, 37, 89 };   // bgR, bgG, bgB — deep navy
}  // namespace

void setDesign(const Design& d) { g_design = d; }
const Design& design() { return g_design; }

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
  // (v1.29.0) eyebrows — base from the runtime design, then per-mood override.
  g.browEnable = design().browEnable;
  g.browLift   = design().browLift;
  g.lidDir     = 0;   // default: cover from the top
  g.browSlant  = 0;   // + = inner brow lower (angry), - = inner brow up (sad)
  g.browCurve  = 12;  // + = arch up at the middle (cheerful)
  g.browThick  = 6;

  int gx = p.gazeDx, gy = p.gazeDy;

  switch (p.mood) {
    // (v1.38.0) kawaii proportions after docs/face_and_mouth.png: every open
    // eye is a TALL oval (~5:8, squash ~160); moods change height + lids.
    case FACE_ALERT:                     // listening: a touch taller, attentive
      g.squash = 168;  g.pupilPct = 50;  gx = 0;  gy = 0;
      g.browLift = 6;  g.browCurve = 18;  // attentive, slightly raised arches
      break;
    case FACE_THINK:                     // thinking: look up, tiny bottom sliver removed
      g.openPct = 98;                    // tiny sliver covered (2%)
      g.squash = 150;                    // slightly shorter than calm
      g.pupilPct = 30;
      g.lidDir = 1;                      // cover from the BOTTOM, not the top
      // (v1.41.1) "hmm...": brows ON (they are off by default) and lopsided —
      // the brow on the side the eyes look toward rises, the other drops.
      g.browEnable = true;
      g.browLift = 8;  g.browCurve = 10;  g.browAsym = 12;
      gy = -3;                           // look up; x follows the glance (v1.41.0)
      break;
    case FACE_TALK: {                    // talking: eyes open wider with the voice
      const int mo = clamp(p.mouthOpenPct, 0, 100);
      int o = 72 + mo * 28 / 100;  if (o > 100) o = 100;
      g.openPct = o;
      g.squash = 160;  g.pupilPct = 40;
      g.browLift = 8;  g.browCurve = 10;
      break;
    }
    case FACE_SAD:                       // sad: heavy lids, drooped, pupil down
      g.openPct = g.openPct * 60 / 100;  // upper lid drops: droopy, downcast
      g.squash = 130;  g.pupilPct = 34;
      g.browLift = 12; g.browSlant = -25; g.browCurve = -8;  // inner brow up
      break;
    case FACE_ANGRY:                     // (v1.29.0) angry: brows slant down inward
      g.openPct = 100;  g.squash = 140;  g.pupilPct = 45;  gx = 0;  gy = 0;
      g.browEnable = true;               // angry is the one mood that needs brows
      // (v1.38.0) the tall eyes sit high, so the brows hug them: less lift and
      // slant (slant scales with ky, which is now ~45 px).
      g.browLift = 4;  g.browSlant = 20; g.browCurve = -6;  g.browThick = 8;
      break;
    case FACE_HAPPY:                     // (v1.27.0) delighted "^^" closed eyes
      g.eyeStyle = 1;                    // the painter draws an upward-curving arch
      g.openPct = 100;  g.squash = 100; g.pupilPct = 0;   // ky = irisR: chunky "^^"
      g.browLift = 4;  g.browCurve = 35;  // raised cheerful arches
      gx = 0;  gy = 0;
      break;
    case FACE_SURPRISED:                 // (v1.27.0) "whoa!" - extra wide + tall
      g.openPct = 100;  g.squash = 145;  g.pupilPct = 55;   // rounder, "o" mouth
      g.browLift = 2;  g.browCurve = 28;  // brows pulled high
      gx = 0;  gy = 0;
      break;
    case FACE_SLEEPY:                    // (v1.41.0) peacefully asleep "‿ ‿"
      g.eyeStyle = 2;                    // closed, gently curved — content, not droopy
      g.openPct = 100;  g.squash = 100;  g.pupilPct = 0;
      g.browLift = 10; g.browCurve = 14;  // relaxed soft arch (was flat + heavy)
      gx = 0;  gy = 0;
      break;
    default:                             // CALM: round + pleasant, slight tall
      g.squash = 160;  g.pupilPct = 38;   // tall mint oval, docs/face_and_mouth.png
      g.browLift = 8;  g.browCurve = 12;  // neutral soft arch
      break;
  }

  // Gaze → pupil offset (px), clamped so the pupil stays inside the iris.
  const int step = g.irisR / 4;            // (v1.41.1) 1 gaze unit = 25% of the iris radius
  const int maxOff = (g.irisR * 80) / 100;  // (v1.41.1) was 55%: glances read now the whole eye moves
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

static void drawEye(uint16_t* buf, int W, int H, int cx, int cy, int eyeIndex,
                    const Params& g) {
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
  const float soft = design().softRim;

  // The eye is a FLAT glowing disc: one solid colour, no radial gradient,
  // no pupil, no glint — the plain "robot assistant" look of docs/face.png
  // (two round lights on a dark screen). Colour tuned to the reference
  // photo's eye (~46,241,250, measured). `pupilPct` / `gazeX` / `gazeY`
  // stay in the pose API for the frame picker but are not drawn.
  const int er = design().eyeR, eg = design().eyeG, eb = design().eyeB;
  const int br = design().bgR,  bgc = design().bgG, bb = design().bgB;

  // Eyelid: the `coveredFrom`-fraction of the eye is painted black.
  // lidDir == 0 (default): cover from the TOP  (sleepy / blink).
  // lidDir == 1:         cover from the BOTTOM (thinking / looking up).
  // Skipped for the HAPPY arch (it is a *closed* eye expression).
  const float coveredFrom = (100 - g.openPct) / 100.0f;
  const bool happyArch = (g.eyeStyle == 1);
  const bool sleepArc  = (g.eyeStyle == 2);
  const bool lidFromBottom = (g.lidDir == 1);
  // (v1.38.0 fix) a BOTTOM lid rises from the bottom edge. It used the top-lid
  // formula, so THINK's "2% from the bottom" hid ~98% of the eye.
  const float lidY = lidFromBottom
      ? cy + ky - 2.0f * (float)ky * coveredFrom
      : cy - ky + 2.0f * (float)ky * coveredFrom;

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
        const float top = (float)cy - design().archPeak * (float)ky * (1.0f - f);
        const float bot = top + design().archThick * (float)ky;
        if ((float)py < top || (float)py > bot) continue;
        buf[row + (uint32_t)px] = rgb565(er, eg, eb);   // flat fill
        continue;
      }
      if (sleepArc) {
        // (v1.41.0) ASLEEP "‿ ‿": a gentle downward-curving closed eye — the
        // happy arch flipped and thinner, so the sleeping face looks content
        // rather than the old heavy, droopy (sad-looking) half-lids.
        const float fx = (px - cx) * invX;
        if (fx < -1.0f || fx > 1.0f) continue;
        const float f = fx * fx;
        const float bot = (float)cy + 0.45f * design().archPeak * (float)ky * (1.0f - f);
        const float top = bot - 0.6f * design().archThick * (float)ky;
        if ((float)py < top || (float)py > bot) continue;
        buf[row + (uint32_t)px] = rgb565(er, eg, eb);
        continue;
      }

      if (lidFromBottom ? ((float)py > lidY) : ((float)py < lidY)) continue;  // covered by the eyelid

      // Flat fill; only the soft rim fades into the background colour.
      float r  = br  + (er - br)  * covIris;
      float g2 = bgc + (eg - bgc) * covIris;
      float b  = bb  + (eb - bb)  * covIris;
      buf[row + (uint32_t)px] = rgb565((int)r, (int)g2, (int)b);
    }
  }

  // (v1.29.0) eyebrows — a curved line painted above each eye. eyeIndex mirrors
  // the slant so both eyes' inner brows move together (angry = inner lower).
  if (g.browEnable && g.browThick > 0) {
    // (v1.41.1) quizzical asymmetry: eyeIndex 1 (screen right) is the "looked
    // toward" eye when gazeX > 0, eyeIndex 0 when gazeX < 0.
    int lift = g.browLift, curve = g.browCurve;
    if (g.browAsym != 0 && g.gazeX != 0) {
      const bool toward = (g.gazeX > 0) == (eyeIndex == 1);
      if (toward) { lift += g.browAsym;      curve += 20; }
      else        { lift -= g.browAsym / 2;  curve  = 0;  }
    }
    const int baseY = (int)((float)cy - (float)ky - (float)lift);
    const float half = (float)g.browThick / 2.0f;
    const int sgn = (eyeIndex == 0) ? 1 : -1;  // left: inner at +x, right: inner at -x
    int x0 = cx - irisR - 1,  x1 = cx + irisR + 1;
    if (x0 < 0) x0 = 0;
    if (x1 >= W) x1 = W - 1;
    for (int px = x0; px <= x1; ++px) {
      const float t = (float)(px - cx) / (float)irisR;          // -1..1 outer->inner (left)
      const float slantOff = (float)g.browSlant * (float)sgn * t * (float)ky / 100.0f;
      const float curveOff = -(float)curve * (1.0f - t * t) * (float)ky / 100.0f;
      const float by = (float)baseY + slantOff + curveOff;
      int y0 = (int)(by - half) - 1,  y1 = (int)(by + half) + 1;
      if (y0 < 0) y0 = 0;
      if (y1 >= H) y1 = H - 1;
      for (int py = y0; py <= y1; ++py) {
        buf[(uint32_t)py * (uint32_t)W + (uint32_t)px] = rgb565(er, eg, eb);
      }
    }
  }
}

void render(uint16_t* buf, int bufW, int bufH, const Params& pose) {
  if (!buf || bufW <= 0 || bufH <= 0) return;
  // Clear the whole buffer to the background (v1.38.0: navy, was black).
  const uint16_t bg = rgb565(design().bgR, design().bgG, design().bgB);
  for (int i = 0; i < bufW * bufH; ++i) buf[i] = bg;
  // (v1.41.0) the gaze really moves the eyes (and their brows) now — the flat
  // discs have no pupil, so the whole eye shifts toward where it looks.
  drawEye(buf, bufW, bufH, pose.cxL + pose.gazeX, pose.cyL + pose.gazeY, 0, pose);  // left eye
  drawEye(buf, bufW, bufH, pose.cxR + pose.gazeX, pose.cyR + pose.gazeY, 1, pose);  // right eye
}

}  // namespace FaceSprite