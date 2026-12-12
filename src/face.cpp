#include "face.h"
#include <cstring>
#include <cmath>

// Timing defaults (runtime-overridable by a loaded face preset).
namespace Face {
  uint32_t kBlinkPeriodMs = 2800u;
  uint32_t kBlinkClosedMs = 180u;
  uint32_t kHappyHoldMs   = 3500u;
  uint32_t kSurpriseMs    = 600u;
  uint32_t kSleepyIdleMs  = 20000u;
}

// =====================================================================
//  face.cpp — the pure Avatar logic (ROADMAP-face.md).
//  All math is integer + deterministic so the host suite can assert exact
//  values. Ranges are clamped defensively (inputs come from the LVGL timer
//  and can never be trusted to be in-bounds).
// =====================================================================

FaceColor faceAccentForTier(int t) {
  // LOW green / MEDIUM blue / HARD amber (ROADMAP-face.md "Per-tier accent
  // colour" + ROADMAP-models.md tier list: echo/atlas/oracle).
  switch (t) {
    case 1: return { 80, 150, 255 };   // MEDIUM / atlas — blue
    case 2: return { 255, 190, 80 };   // HARD / oracle  — amber
    default: return { 90, 220, 120 };  // LOW / echo (and any unknown tier)
  }
}

FaceColor faceAccentBlend(FaceColor a, FaceColor b, uint8_t blend) {
  if (blend > 100) blend = 100;
  const uint16_t w   = (uint16_t)blend;      // weight toward b
  const uint16_t inv = 100u - w;             // weight toward a
  FaceColor r;
  r.r = (uint8_t)((a.r * inv + b.r * w) / 100u);
  r.g = (uint8_t)((a.g * inv + b.g * w) / 100u);
  r.b = (uint8_t)((a.b * inv + b.b * w) / 100u);
  return r;
}

// (v1.41.0) THINK glance: hold up-right, slide to up-left, hold, slide back.
int faceThinkGlanceDx(uint32_t sinceMs) {
  const uint32_t c = sinceMs % kFaceThinkGlanceMs;          // 4 s cycle
  const uint32_t hold = 1600u, move = 400u;
  if (c < hold)                 return 3;                                   // up-right
  if (c < hold + move)          return 3 - (int)(((c - hold) * 6u) / move);  // slide left
  if (c < 2u * hold + move)     return -3;                                  // up-left
  return -3 + (int)(((c - 2u * hold - move) * 6u) / move);                  // slide back
}

// A symmetric triangle wave 0..span with period span*2 (ms). Pure.
static int triangle(uint32_t t, int span) {
  if (span <= 0) return 0;
  const uint32_t period = (uint32_t)span * 2u;
  const int p = (int)(t % period);
  return (p < span) ? p : (span * 2 - p);
}

// Blink: eyes fully open except for a brief closure every kBlinkPeriodMs.
static int blinkEye(uint32_t nowMs) {
  const uint32_t phase = nowMs % Face::kBlinkPeriodMs;
  if (phase >= Face::kBlinkClosedMs) return 100;              // open
  const int d    = (int)phase;
  const int half = (int)Face::kBlinkClosedMs / 2;
  if (d < half) return 100 - (88 * d) / half;                 // closing -> ~12
  return 12 + (88 * (d - half)) / ((int)Face::kBlinkClosedMs - half);   // re-opening
}

// clamp a value to [0,100]
static int pc(int v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }

// --- face skins (v1.18.0): pure registry + name mapping --------------------

const char* faceSkinName(int skin) {
  switch (skin) {
    case FACE_SKIN_EYES: return "eyes";
    default:             return "?";
  }
}

int faceSkinIndexForName(const char* name) {
  if (!name) return -1;
  if (strcmp(name, "eyes") == 0) return FACE_SKIN_EYES;
  return -1;   // unknown — caller keeps the current skin
}

int faceSkinNextIndex(int skin) {
  if (skin < 0) skin = 0;             // defensive: wrap any out-of-range input
  return (skin + 1) % kFaceSkinCount;
}

FaceParams faceParamsFor(AssistantState s, uint32_t nowMs, uint32_t sinceMs, int ampPct, bool sad, bool happy) {
  FaceParams p;
  p.accent      = faceAccentForTier(0);        // default LOW; glue overrides
  p.eyeOpenPct  = blinkEye(nowMs);
  p.listening   = (s == ST_LISTEN);
  p.thinkPct    = 0;
  p.breathePct  = 20 + triangle(nowMs, 120) / 10;   // ~20..32 gentle body swell

  // (v1.16.0) mood + gaze — the shared expressive guide every skin renders.
  p.mood = FACE_CALM;
  p.gazeDx = 0;
  p.gazeDy = 0;
  switch (s) {
    case ST_SPEAK:
      p.mood = FACE_TALK;
      p.gazeDy = 1;                              // looks slightly down at "you"
      break;
    case ST_LISTEN:
      p.mood = FACE_ALERT;
      break;
    case ST_THINK:
      p.mood = FACE_THINK;
      p.gazeDx = faceThinkGlanceDx(sinceMs);     // (v1.41.0) up-right <-> up-left
      p.gazeDy = -2;
      break;
    default:                                     // ST_IDLE
      // (v1.41.0) eyes rest centred: since gaze now really moves the eyes, the
      // old 800 ms drift would make the idle face jump around.
      break;
  }

  // (v1.27.0) kawaii-expression moods — derived from timing, not just state.
  if (s == ST_LISTEN && sinceMs < Face::kSurpriseMs) {
    p.mood = FACE_SURPRISED;                     // "oh! someone's talking to me"
    p.gazeDx = 0; p.gazeDy = 0;                  // big wide stare, centred
  }
  if (s == ST_IDLE) {
    if (happy)       p.mood = FACE_HAPPY;        // reply just finished: "^^"
    else if (sinceMs >= Face::kSleepyIdleMs) {
      p.mood = FACE_SLEEPY;                      // (v1.41.0) asleep: closed eyes + Zs
      p.gazeDx = 0; p.gazeDy = 0;
    }
  }

  if (sad) {
    p.mood = FACE_SAD;                           // an AI error beats everything
    p.gazeDx = 0;
    p.gazeDy = 2;                                // eyes droop down
  }

  switch (s) {
    case ST_SPEAK:
      // Mouth tracks the live playback amplitude (jaws = peak energy).
      p.mouthOpenPct = 8 + (92 * pc(ampPct)) / 100;   // 8 (silence) .. 100 (loud)
      break;
    case ST_LISTEN:
      // SURPRISED opens as a round "o"; settled listening is slightly parted.
      p.mouthOpenPct = (p.mood == FACE_SURPRISED) ? 45 : 16;
      break;
    case ST_THINK:
      // A 0..100 sweep (repeat every ~2.5 s) driving the spinner/dots.
      p.thinkPct    = (int)((sinceMs / 25u) % 101u);
      p.mouthOpenPct = 8;                             // lips pressed while thinking
      break;
    default:                                          // ST_IDLE
      // Idle lips pulse subtly with the breathing swell (feels alive); HAPPY
      // opens a contented little smile, SLEEPY relaxes to a thin line.
      if (p.mood == FACE_HAPPY)      p.mouthOpenPct = 20;
      else if (p.mood == FACE_SLEEPY) p.mouthOpenPct = 6;
      else                           p.mouthOpenPct = 8 + (p.breathePct / 8);
      break;
  }
  return p;
}
// ---------------------------------------------------------------------------
// (v1.37.0) live mood preview — `face mood <name>` pins a mood on the board.
// ---------------------------------------------------------------------------
namespace {
const char* const kMoodNames[] = { "calm", "alert", "think", "talk", "sad",
                                   "happy", "surprised", "sleepy", "angry" };
const int kMoodCount = (int)(sizeof(kMoodNames) / sizeof(kMoodNames[0]));
}  // namespace

int faceMoodFromName(const char* name) {
  if (!name) return -1;
  for (int i = 0; i < kMoodCount; ++i)
    if (strcmp(name, kMoodNames[i]) == 0) return i;
  return -1;
}

const char* faceMoodName(int mood) {
  return (mood >= 0 && mood < kMoodCount) ? kMoodNames[mood] : "?";
}

void faceApplyMoodOverride(FaceParams& p, int mood) {
  if (mood < 0 || mood >= kMoodCount) return;
  p.mood = (FaceMood)mood;
  p.gazeDx = 0;
  p.gazeDy = 0;
  switch (p.mood) {
    case FACE_TALK:      p.mouthOpenPct = 55; break;   // mid-sentence
    case FACE_SURPRISED: p.mouthOpenPct = 45; break;
    case FACE_ALERT:     p.mouthOpenPct = 16; break;
    case FACE_HAPPY:     p.mouthOpenPct = 20; break;
    case FACE_SLEEPY:    p.mouthOpenPct = 6;  break;
    case FACE_SAD:       p.mouthOpenPct = 8;  p.gazeDy = 2; break;
    case FACE_THINK:     p.mouthOpenPct = 8;  p.gazeDx = 2; p.gazeDy = -2; break;
    default:             p.mouthOpenPct = 8 + (p.breathePct / 8); break;
  }
}

// ---------------------------------------------------------------------------
// (v1.41.0) floating Zs while asleep.
// ---------------------------------------------------------------------------
FaceZzz faceZzzAt(uint32_t nowMs, int i) {
  if (i < 0) i = 0;
  if (i >= kFaceZzzCount) i = kFaceZzzCount - 1;
  const uint32_t stagger = kFaceZzzPeriodMs / (uint32_t)kFaceZzzCount;
  const uint32_t t = (nowMs + (uint32_t)i * stagger) % kFaceZzzPeriodMs;
  const int prog = (int)((t * 100u) / kFaceZzzPeriodMs);       // 0..99

  FaceZzz z;
  // Rise ~70 px, drift ~36 px right, with a gentle sideways sway.
  z.dy = -(prog * 70) / 100;
  z.dx = (prog * 36) / 100 + (triangle(t, 500) * 8) / 500 - 4;
  z.sizeIdx = (prog < 34) ? 0 : (prog < 67 ? 1 : 2);
  // Fade in over the first 10 %, out over the last 30 %.
  if (prog < 10)      z.opa = (255 * prog) / 10;
  else if (prog > 70) z.opa = (255 * (100 - prog)) / 30;
  else                z.opa = 255;
  return z;
}

// ---------------------------------------------------------------------------
// (v1.38.0) kawaii mouth: chord + depth -> circle arc for lv_arc.
// ---------------------------------------------------------------------------
FaceArcGeom faceMouthArc(int cx, int topY, int chord, int depth, int thick, bool frown) {
  if (chord < 4) chord = 4;
  if (thick < 1) thick = 1;
  if (depth < 2) depth = 2;
  if (depth > chord / 2) depth = chord / 2;
  const double half = chord / 2.0;
  const double R = (half * half + (double)depth * depth) / (2.0 * depth);
  double s = half / R;
  if (s > 1.0) s = 1.0;
  const int theta = (int)lround(asin(s) * 180.0 / 3.14159265358979323846);

  FaceArcGeom g;
  g.radius = (int)lround(R);
  g.size = 2 * g.radius + thick;              // lv_arc strokes INSIDE its box
  g.ccx = cx;
  g.ccy = frown ? topY + g.radius : topY + depth - g.radius;
  g.x = g.ccx - g.size / 2;
  g.y = g.ccy - g.size / 2;
  g.a0 = frown ? 270 - theta : 90 - theta;   // 90 = bottom, 270 = top
  g.a1 = frown ? 270 + theta : 90 + theta;
  return g;
}
