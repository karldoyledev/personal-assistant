#include "face.h"
#include <cstring>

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
    case FACE_SKIN_DOT:        return "dot";
    case FACE_SKIN_RETRO:      return "retro";
    case FACE_SKIN_RING:       return "ring";
    case FACE_SKIN_ANKI:       return "anki";
    case FACE_SKIN_TAMAGOTCHI: return "tamagotchi";
    case FACE_SKIN_BMO:        return "bmo";
    case FACE_SKIN_AIBO:       return "aibo";
    case FACE_SKIN_EYES:       return "eyes";
    default:                   return "?";
  }
}

int faceSkinIndexForName(const char* name) {
  if (!name) return -1;
  if (strcmp(name, "dot") == 0)        return FACE_SKIN_DOT;
  if (strcmp(name, "retro") == 0)      return FACE_SKIN_RETRO;
  if (strcmp(name, "ring") == 0)       return FACE_SKIN_RING;
  if (strcmp(name, "anki") == 0)       return FACE_SKIN_ANKI;
  if (strcmp(name, "tamagotchi") == 0) return FACE_SKIN_TAMAGOTCHI;
  if (strcmp(name, "bmo") == 0)        return FACE_SKIN_BMO;
  if (strcmp(name, "aibo") == 0)       return FACE_SKIN_AIBO;
  if (strcmp(name, "eyes") == 0)       return FACE_SKIN_EYES;
  return -1;   // unknown — caller keeps the current skin
}

int faceSkinNextIndex(int skin) {
  if (skin < 0) skin = 0;             // defensive: wrap any out-of-range input
  return (skin + 1) % kFaceSkinCount;
}

FaceParams faceParamsFor(AssistantState s, uint32_t nowMs, uint32_t sinceMs, int ampPct, bool sad) {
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
      p.gazeDx = 2; p.gazeDy = -2;               // eyes up-right (thinking)
      break;
    default:                                     // ST_IDLE
      // Pupils drift lazily: x steps -3..3 every 800 ms, y -1..1 every 2.4 s.
      p.gazeDx = (int)((nowMs / 800u) % 7u) - 3;
      p.gazeDy = (int)((nowMs / 2400u) % 3u) - 1;
      break;
  }
  if (sad) {
    p.mood = FACE_SAD;
    p.gazeDx = 0;
    p.gazeDy = 2;                                // eyes droop down
  }

  switch (s) {
    case ST_SPEAK:
      // Mouth tracks the live playback amplitude (jaws = peak energy).
      p.mouthOpenPct = 8 + (92 * pc(ampPct)) / 100;   // 8 (silence) .. 100 (loud)
      break;
    case ST_LISTEN:
      p.mouthOpenPct = 16;                            // slightly parted, ready
      break;
    case ST_THINK:
      // A 0..100 sweep (repeat every ~2.5 s) driving the spinner/dots.
      p.thinkPct    = (int)((sinceMs / 25u) % 101u);
      p.mouthOpenPct = 8;                             // lips pressed while thinking
      break;
    default:                                          // ST_IDLE
      // Idle lips pulse subtly with the breathing swell (feels alive).
      p.mouthOpenPct = 8 + (p.breathePct / 8);
      break;
  }
  return p;
}