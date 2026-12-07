#pragma once
#include <cstdint>
#include <cstddef>

// =====================================================================
// face_preset.h — savable / loadable face + mood design presets (JSON).
//
// Pure, Arduino / LVGL-free so it compiles under `pio test -e native`.
// JSON is a minimal hand-rolled subset (no ArduinoJson dependency):
//   objects { }, arrays [ ], strings " ", numbers (int / float), booleans.
//
// Every field is 1:1 with the Face Sprite Studio knobs so a look designed
// in the studio can be saved, reloaded, and switched between at runtime.
// =====================================================================

namespace FacePreset {

// All tunable face / mood / design settings.
//   eye / sprite design        -> face_sprite.cpp (drawEye)
//   mouth & blush design       -> main.cpp   (createFace / faceMoodCommon)
//   mood timings               -> face.cpp   (faceParamsFor)
//   per-mood mouth geometry    -> main.cpp   (faceMoodCommon)
struct Settings {
  char name[32];          // preset name

  // --- eye / sprite design (face_sprite.cpp) ---
  uint8_t eyeR, eyeG, eyeB;   // flat disc fill colour (44, 236, 250)
  float   softRim;            // AA / glow edge width (0.24)
  int     eyeStyle;           // 0 = flat glow disc, 1 = happy "^^" arch
  float   archPeak;           // arch parabola height (0.80)
  float   archThick;          // arch band thickness (0.55)
  int     irisR;              // base iris radius (36)

  // (v1.29.0) eyebrows (face_sprite.cpp) — base brow design, preset-storable.
  int     browLift;           // px the brow sits above the eye top (8)
  int     browSlant;          // -100..100, + = inner brow lower (angry) (0)
  int     browCurve;          // -100..100, + = arch up at middle (12)
  int     browThick;          // brow line thickness px (6)
  bool    browEnable;         // false = no eyebrows (true)

  // --- mouth & blush design (main.cpp) ---
  uint8_t mouthR, mouthG, mouthB;   // mouth colour (44, 236, 250)
  uint8_t blushR, blushG, blushB;   // blush colour (255, 138, 160)
  uint8_t blushOpa;                 // blush opacity (110)
  int     blushSize;                // blush diameter (20)
  int     blushDx;                  // blush x offset from eye centre (-10)
  int     blushDy;                  // blush y offset from face CY (42)

  // --- mood timings in ms (face.cpp) ---
  uint32_t happyHoldMs;     // 3500  — IDLE stays HAPPY (^^) this long after a reply
  uint32_t surpriseMs;      // 600   — LISTEN starts SURPRISED this long
  uint32_t sleepyIdleMs;    // 60000 — quiet IDLE this long before SLEEPY
  uint32_t blinkPeriodMs;   // 2800  — ms between blinks
  uint32_t blinkClosedMs;   // 180   — ms each blink takes

  // --- per-mood mouth geometry: [w, h, y, r, extra] ---
  // calm / happy / sad  -> smileArc(w, h, y)
  // alert / think / talk / sleepy -> mouthBar(w, h, y, r)
  // talk: h = talkHBase + amp * talkHAmp / 100 ; y values are offsets from FACE_CY
  int calmW, calmH, calmY;
  int happyW, happyH, happyY;
  int surpW, surpH, surpY, surpR;
  int alertW, alertH, alertY, alertR;
  int thinkW, thinkH, thinkY, thinkR;
  int talkW, talkHBase, talkY, talkR, talkHAmp;
  int sleepyW, sleepyH, sleepyY, sleepyR;
  int sadW, sadH, sadY;

  // --- modulation scales ---
  int breathSmileScale;   // 18  (calm / happy width grows with breath)
  int talkAmpScale;       // 30  (talk height grows with playback amplitude)

  // --- (v1.38.0) kawaii layout after docs/face_and_mouth.png ---
  // calm / happy / sad mouths are now ONE round-capped stroke: [w,h,y] =
  // chord width, depth (sagitta), top edge offset from FACE_CY (see
  // faceMouthArc in face.h). A bar radius >= 99 means a full pill/circle.
  uint8_t bgR, bgG, bgB;  // screen background (27, 37, 89) — deep navy
  int     eyeSep;         // px between the two eye centres (200)
  int     eyeCy;          // eye centre y on the 320x240 screen (64)
  int     mouthThick;     // smile / frown stroke width px (10)
};

// Built-in defaults — the shipped v1.27.1 kawaii look.
extern const Settings kDefaultSettings;

// --- JSON (minimal subset, no external library) -----------------------

// Emit settings as compact JSON into `buf` (includes the "name" field).
// Returns bytes written including the terminating NUL, or -1 if `buf`
// is too small. Never writes past `size`.
int facePresetToJson(const Settings& s, char* buf, size_t size);

// Parse JSON into `s` and copy the "name" field into `name_out`.
// Returns 0 on success, -1 on any parse error (caller keeps its own
// defaults on failure — malformed NVS data never bricks the face).
int facePresetFromJson(const char* json, Settings& s, char* name_out,
                       size_t name_size);

// (v1.37.0) Live tuning: parse a PARTIAL JSON on top of `base` — every field
// the JSON leaves out keeps base's value (facePresetFromJson falls back to
// kDefaultSettings instead). `s` may alias `base`. Returns 0 on success, -1
// on a parse error (s is then left untouched).
int facePresetMergeJson(const char* json, const Settings& base, Settings& s);

// Round-trip check: emit then re-parse, compare field-by-field. Useful for
// verifying the writer / reader stay in sync.
bool facePresetRoundTripOk(const Settings& s);

}  // namespace FacePreset
