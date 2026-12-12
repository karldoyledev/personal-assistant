#pragma once
#include <cstdint>
#include "state_machine.h"   // AssistantState (pure, host-testable)

// The assistant's face (ROADMAP-face.md — the "Avatar" Phase-2 element).
//
// This is the PURE, Arduino-free, host-testable analog of the face: it turns the
// assistant state + a wall clock + a (playback) amplitude into the small set of
// numbers the procedural LVGL widget(s) render. The LVGL rendering itself stays
// in src/main.cpp (thin glue, dev rule §1.6) — this module only owns the *logic*
// of "what should the face look like right now", so it can be unit-tested on a
// PC.
//
//   blink     : periodic eye closure (works in every state — faces blink)
//   breath    : a gentle body/head swell so IDLE still feels alive
//   mouth     : opens with playback amplitude while SPEAK; small otherwise
//   think     : a 0..100 sweep that drives the THINK spinner/dots
//   listening : LISTEN shows "ears"/a highlight ring
//   mood      : the expressive state each skin renders — IDLE=calm,
//               LISTEN=alert, THINK=thinking, SPEAK=talking, error=sad
//   gaze      : pupil drift guide (dx/dy in -3..3 px) so the eyes look around
//               lazily in IDLE and "up-right while thinking" etc.
//   accent    : per-tier colour (LOW green / MEDIUM blue / HARD amber) — the
//               LVGL glue overrides this with the tier actually in play.

// The blink rhythm — exposed so host tests can target a known phase.
// Timings are runtime-overridable by a loaded face preset (see face_preset).
namespace Face {
  extern uint32_t kBlinkPeriodMs;   // ms between blinks (default 2800)
  extern uint32_t kBlinkClosedMs;   // ms each blink takes (default 180)
  // (v1.27.0) kawaii-expression timing windows:
  extern uint32_t kHappyHoldMs;     // ms the face stays HAPPY (^^) after a reply finishes (default 3500)
  extern uint32_t kSurpriseMs;      // ms of SURPRISED (wide eyes + "o") as LISTEN begins (default 600)
  extern uint32_t kSleepyIdleMs;    // ms of quiet IDLE before the face dozes off (SLEEPY) (default 60000)
}

struct FaceColor {
  uint8_t r, g, b;
};

// (v1.16.0) The assistant state machine maps onto these moods every skin
// renders (a skin may shade them differently, but the concept is shared):
enum FaceMood {
  FACE_CALM,    // IDLE        - relaxed, present, breathing
  FACE_ALERT,   // LISTEN      - ears open, listening for speech
  FACE_THINK,   // THINK       - concentrating (spinner / dots)
  FACE_TALK,    // SPEAK       - mouth follows playback amplitude
  FACE_SAD,     // AI error    - droop + dim (glue sets it while a warning shows)
  // (v1.27.0) kawaii-expression moods:
  FACE_HAPPY,      // a reply just finished - closed "^^" eyes + a smile + blush
  FACE_SURPRISED,  // LISTEN begins - very wide eyes + a round "o" mouth
  FACE_SLEEPY,     // IDLE too long - peacefully asleep: closed eyes + floating Zs
  // (v1.29.0) expressive brows: angry = inner brows slant down + thick
  FACE_ANGRY       // brows slant down inward, thick, intense frown mouth
};

struct FaceParams {
  int       eyeOpenPct;    // 0..100  — blink curve (100 = wide open)
  int       mouthOpenPct;  // 0..100  — SPEAK: follows playback amplitude
  int       thinkPct;      // 0..100  — THINK: animated sweep (drives spinner)
  bool      listening;     // LISTEN: highlight ears / ring
  FaceColor accent;        // per-tier accent (default LOW green; glue overrides)
  int       breathePct;    // 0..100  — idle breathing swell (~20..32)
  // (v1.16.0) expressive layer — every skin renders the same mood/pose guide.
  FaceMood  mood;          // what the face is *feeling* right now
  int       gazeDx;        // -3..3   pupil x-offset guide (eyes look around)
  int       gazeDy;        // -3..3   pupil y-offset guide
};

// --- face skins (v1.22.0) ---
// ONE look over the pure FaceParams: EYES — the "robot personal assistant"
// face of docs/face.png: two FLAT solid-cyan glow discs (v1.26.0; no pupil,
// no gradient, no glint) with the full animation kept — shape per mood
// (vertical squash / width), emotional blink via the eyelid, idle breathing
// bob, talking eyes — chosen by a custom frame picker. (v1.21.0 PRUNED
// retro/ring/anki/bmo/aibo; v1.22.0 removed the dot + tamagotchi skins —
// the user kept only the default EYES.) Pure so the registry + name mapping
// stay host-testable.
enum FaceSkin {
  FACE_SKIN_EYES = 0,
};
const int kFaceSkinCount = 1;  // just FACE_SKIN_EYES

// "eyes" (NULL / out of range -> "?").
const char* faceSkinName(int skin);
// "eyes" -> FACE_SKIN_EYES; anything else -> -1 (caller keeps the skin).
int faceSkinIndexForName(const char* name);
// Next skin, wrapping 0..(count-1); out-of-range input wraps from 0.
int faceSkinNextIndex(int skin);

// --- (v1.37.0) live mood preview ---
// "calm|alert|think|talk|sad|happy|surprised|sleepy|angry" -> FaceMood;
// anything else (incl. NULL) -> -1. Case-sensitive (the CLI lowercases).
int faceMoodFromName(const char* name);
// FaceMood -> its name ("?" when out of range).
const char* faceMoodName(int mood);
// Pin `p` to `mood` for the `face mood <name>` preview: sets the mood and a
// representative mouth / gaze so every mood can be inspected on the TFT
// without waiting for the state machine to reach it. Out-of-range = no-op.
void faceApplyMoodOverride(FaceParams& p, int mood);

// --- (v1.38.0) kawaii mouth geometry ---
// The mouth of docs/face_and_mouth.png is ONE thick round-capped stroke: a
// shallow "U" (smile) or its flip (frown). faceMouthArc() turns the designer's
// numbers — chord width, depth (sagitta), top edge, stroke — into the circle
// an LVGL lv_arc needs, and the studio uses the same math, so both draw the
// same curve. Depth is clamped to 2..chord/2 (a semicircle at most).
struct FaceArcGeom {
  int x, y;         // top-left of the lv_arc object (px)
  int size;         // lv_arc object width == height (px)
  int ccx, ccy;     // circle centre (px)
  int radius;       // radius of the stroke CENTRE line (px)
  int a0, a1;       // LVGL bg angles, clockwise from 3 o'clock (deg)
};
//   cx    — horizontal centre of the mouth
//   topY  — y of the mouth's top edge (smile: the two tips; frown: the crown)
//   chord — tip-to-tip width; depth — how far the curve dips (or rises)
//   thick — stroke width; frown — false = smile "U", true = frown
FaceArcGeom faceMouthArc(int cx, int topY, int chord, int depth, int thick, bool frown);

// --- (v1.41.0) THINK glance ---
// While thinking the eyes look up-right, slide across to up-left and back, on
// a kFaceThinkGlanceMs cycle. Returns the gaze x guide (-3..3).
const uint32_t kFaceThinkGlanceMs = 4000u;
int faceThinkGlanceDx(uint32_t sinceMs);

// --- (v1.41.0) floating "Z z Z" while the face sleeps ---
// Three Zs drift up and to the right from above the right eye, growing as they
// rise and fading out at the top, staggered so one is always on the way up.
// Pure: (nowMs, index) -> where that Z is right now.
const int      kFaceZzzCount    = 3;
const uint32_t kFaceZzzPeriodMs = 3000u;   // one Z's full rise
struct FaceZzz {
  int dx, dy;    // offset from the Z origin (px): dx >= 0 drifts right, dy <= 0 rises
  int sizeIdx;   // 0 = small, 1 = medium, 2 = big (glue maps to fonts)
  int opa;       // 0..255
};
//   i outside 0..kFaceZzzCount-1 is clamped.
FaceZzz faceZzzAt(uint32_t nowMs, int i);

// Per-tier accent colour (ROADMAP-face.md "Per-tier accent colour"):
//   0 = LOW green · 1 = MEDIUM blue · 2 = HARD amber. Anything else -> LOW
// (defensive — invalid tier never yields an invalid colour).
FaceColor faceAccentForTier(int tierIndex);

// Blend accent `a` toward `b` by blend (0..100, clamped). The LVGL glue uses it
// for a smooth colour transition when the tier changes mid-session.
FaceColor faceAccentBlend(FaceColor a, FaceColor b, uint8_t blend);

// The authoritative "what should the face look like right now". Deterministic
// for fixed inputs, so it is trivially host-testable and predictable.
//   nowMs   — wall clock (drives blink / think sweep / breathing)
//   sinceMs — ms since the current assistant state began
//   ampPct  — 0..100 playback amplitude while speaking, else ~0
//   sad     — (v1.16.0) AI error active; overrides the mood to FACE_SAD
//   happy   — (v1.27.0) a reply just finished (IDLE only); overrides to
//             FACE_HAPPY (^^ + smile) while true
FaceParams faceParamsFor(AssistantState s, uint32_t nowMs, uint32_t sinceMs, int ampPct, bool sad = false, bool happy = false);