# ROADMAP-face — the assistant's face (post-MVP avatar)

> **ARCHIVED 2026-12-12 — reference only, not a plan.** Anything still open below was dropped.
> Active plan → [`../ROADMAP.md`](../ROADMAP.md).

> **Purpose — give the assistant a face.** An animated, procedural **LVGL avatar** on the 2.8" TFT
> that reacts to the assistant's state machine (IDLE / LISTEN / THINK / SPEAK) and to audio amplitude
> while speaking. This is a **display / UI** feature — it is **not AI** (the AI pipeline lives in
> [`ROADMAP-voice.md`](ROADMAP-voice.md) and merely *drives* this face via state + audio amplitude).
>
> **Status:** **BUILT v11 (v1.27.0, 2026-12-06)** — see the ✅ Status block below. It is the **Avatar (face)** element of **Phase 2** ([`ROADMAP-phase2.md`](ROADMAP-phase2.md)) and is driven by the voice pipeline (state + amplitude).
> **Current state:** [`STATUS.md`](../STATUS.md) · **History:** [`CHANGELOG.md`](../CHANGELOG.md) ·
> **Builds on:** the Phase-1 UI/state work — [`archive/ROADMAP-MVP.md`](ROADMAP-MVP.md) (S4 UI shell + S5 state machine) ·
> **Hardware/LVGL rules:** [`FOUNDATION.md`](../FOUNDATION.md).

---

## ✅ Status
- **BUILT v11 — ONE face: `eyes` (v1.29.0, 2026-12-06).**
  v1.22.0 removed `dot` + `tamagotchi` (v1.21.0 had already pruned retro /
  ring / anki / bmo / aibo); the user keeps only the default EYES face.
  **v1.26.0 reverted the *shading* of v1.25.0** (the glossy radial-gradient
  iris + pupil + glint read as "too polished"): the eyes are two **FLAT
  solid-cyan glow discs** — the "robot personal assistant" look of
  `docs/face.png` (measured eye colour ≈ 46,241,250; flat fill, no pupil /
  gradient / glint) — with the sprite *animation* kept (eyelid for blink /
  THINK squint / SAD droop, per-mood squash/width, breathing bob).
  **v1.27.0 = the kawaii expressive pass** the user asked for
  ("make it cuter with kawaii touches and add the other moods"): the flat
  disc look is KEPT and layered with three NEW moods + cuteness.
  **v1.29.0 = expressive brows + default-polish pass:** added a new
  **ANGRY** mood + manipulatable **eyebrows** (per-mood brow height/slant/
  curve/thickness/enable; inner brows slant down for angry, up for sad,
  arched for happy/surprised, heavy/flat for sleepy), default eyes more
  **elongated** (calm squash 102→120 like `docs/face.png`), fuller
  **semi-circle smile** (calm 46×24, happy 70×35), and **blush off by
  default** (`blushOpa=0`, mechanism kept re-enableable via preset).
  All tunable via `FaceSprite::Design` / `FacePreset::Settings` and the
  Face Sprite Studio knobs; the Export tab emits a paste-ready
  `FacePreset::kDefaultSettings` patch for the baked-in flashed default.
  - **EYES** (`face eyes`, the only skin) — two **flat glowing discs**
    rendered by the pure `src/face_sprite.{h,cpp}` module onto a PSRAM
    `lv_canvas`: one saturated cyan, a **softer AA glow rim** (v1.27.0),
    and an **eyelid** for the smooth blink / THINK squint / SAD droop.
    Per-mood poses from the `FaceSprite::poseFor()` frame picker (CALM
    round, LISTEN wide, THINK half-lid squint, TALK opens with the
    amplitude, SAD droop); repainted only when the pose key changes.
    **v1.27.0 new moods:** **HAPPY** = closed **"^^" arch eyes** (`eyeStyle
    1`: a thick upward-curving slit — like ⌒⌒) for ~3.5 s after a spoken
    reply; **SURPRISED** = extra-wide/tall disc (squash 128, fully open);
    **SLEEPY** = heavy drooping lids (openPct capped at 32) after ~60 s of
    quiet IDLE.
  - **KAWAII touches (v1.27.0):** two soft pink **blush cheeks**
    (`kBlushCol` 255,138,160 @ opa 110) tucked below-outer of the eyes,
    shown on CALM/HAPPY/SURPRISED/ALERT and pulsing with the breathing
    swell; the **mouth morphs per mood** — a small breathing **smile arc**
    in idle (the "always-present smile"), a bigger smile on HAPPY, a round
    **"o"** on SURPRISED, a thin line on SLEEPY, the voice-width bar on
    TALK, parted on LISTEN, pressed on THINK, and a **true frown** (top
    half) on SAD (LVGL arcs sweep clockwise from 0° = 3 o'clock, 90° =
    bottom, so smile = `bg_angles(0,180)`, frown = `(180,360)`).
  - Art preview tool: `tools/gen_face_eyes.py` (dependency-free ASCII render
    of every pose incl. the "^^" arch).
  **default face = `eyes`**. Skin registry `FACE_SKIN_EYES` (count 1);
  `face eyes` / BOOT tap / NVS `fc`.
  Host-verified (full native + sanitizer) + `pio run` SUCCESS v1.27.0.
  **✅ HARDWARE-VERIFIED 2026-12-12 (v1.41.2 build 99)** — idle, asleep + floating Zs (v1.41.0), listen/surprised, think (glance + quizzical brows, v1.41.1-2), speak + happy "^^" ending, sad. No bob any more; SLEEPY is now a content "‿ ‿" doze after 20 s.

## How to A/B on the board (after flashing b64)
1. `face` — shows the current skin (`eyes`; the only one).
2. BOOT **tap** while IDLE re-applies the face (wraps on itself); BOOT hold = talk.
3. `idle` / `listen` / `think` / `speak` force-states show each mood's eyes:
   round+smile / surprised-"o"-then-wide / squint / open-with-the-voice; a
   REAL reply ends in ~3.5 s of "^^" + big smile + blush; ~60 s of quiet
   IDLE = sleeping face; `model echo|atlas|oracle` changes the tier accent.
4. The AI-error banner (on a failed call) also turns the eyes sad (droop) +
   a real frown.
5. Watch the smooth blink (~2.8 s cycle), the per-mood shapes and the blush.

> **Design before flashing → Face Sprite Studio** (`tools/sprite_lab/`, see
> `TtsPersonaLab`-style lab): run `tools/sprite_lab/run_sprite_lab.cmd` →
> http://localhost:5180. It renders every mood + the blink with the **same math as
> the firmware** (C# port of `poseFor()`/`drawEye()`), A/Bs v1.24 disc / v1.25
> glossy / v1.26 flat as presets plus any toggle mix, blends your art over the
> git-ignored `docs/face*.png` reference, and **exports the C++ constants** to
> paste into `src/face_sprite.cpp` + `main.cpp` — so a look is decided (and
> logged in the browser) before any firmware rebuild.

---

## Hardware context
Board: Freenove ESP32-S3 WROOM (**FNK0104A**, 2.8" ILI9341 **320×240, no touch**).
Already vendored: **LVGL v8.4.0**, TFT_eSPI, 8 MB PSRAM, WS2812 state LED.
The face is *just an animation layer over the state machine* (`IDLE/LISTEN/THINK/SPEAK`).

## Options compared (free)
| # | Option | Free? | Effort | Fit | Verdict |
|---|---|---|---|---|---|
| 1 | **LVGL-drawn procedural face** (arcs/canvas = eyes + mouth, `lv_timer`/`lv_anim`) | ✅ | Small (~200–400 LOC) | Excellent — zero assets, state-driven | 🥇 Chosen |
| 2 | **Sprite frames + `lv_animimg`** (LVGL 8.4) + free CC0 art | ✅ | Medium | richer look; ~4–16 small frames | 🥈 Combo with #1 |
| 3 | **Port from open-source assistants** (Xiaozhi = reference, ESP-BOX) | ✅ MIT/Apache | Medium | ESP-IDF — borrow idea/assets, not code | 🥉 Reference |
| 4 | **Lottie** (Rlottie) | ✅ | Large (heavy on ESP32) | poor for MVP | ❌ Deferred |
| 5 | **Live2D / 3D avatars** | ✅ | Huge — no renderer on chip | not viable | ❌ Out of scope |

## Chosen approach
1. **Procedural face** rendered with LVGL primitives — the primary face.
   - Eyes: two `lv_arc`/`lv_canvas` shapes — blink, look-around, happy/sad expressions.
   - Mouth: `lv_canvas`/`lv_arc` — opens/closes during `SPEAK`, driven by playback amplitude.
   - State reactions: blink in `IDLE`, ring/ear highlight in `LISTEN`, animated dots in `THINK`, talking mouth in `SPEAK`.
   - Per-tier accent colour (LOW=green, MEDIUM=blue, HARD=amber) so the face colour reflects the model tier — see [`ROADMAP-models.md`](ROADMAP-models.md).
2. **Optional sprite layer** on top (`lv_animimg`) for a more characterful look — frames from free CC0 art, converted to C arrays (RGB565).
3. **Free assets (licence-check each):** Kenney.nl (CC0) · OpenGameArt CC0 · Itch.io free packs · Xiaozhi `main/assets/` (MIT).
4. **Reference to read first:** Xiaozhi-esp32 UI (LVGL, ESP-IDF) and Espressif ESP-BOX animated face.

## Pure face module (dev rule §1.6)
```cpp
// src/face.h (pure, host-testable)
struct FaceParams {
  int   eyeOpenPct;    // 0..100 — blink curve
  int   mouthOpenPct;  // 0..100 — SPEAK: audio amplitude; else fixed
  int   thinkPct;      // 0..100 — THINK: animated dots/progress
  bool  listening;     // LISTEN: ring/ear highlight
  Color accent;        // per-tier accent (LOW=green, MEDIUM=blue, HARD=amber)
};
FaceParams faceParamsFor(AssistantState s, uint32_t nowMs, uint32_t sinceMs, uint8_t ampPct);
```
LVGL rendering (the actual widgets) stays in thin glue (`src/main.cpp`).

## Where it plugs in (the archived Phase-1 stages)
| Phase 1 stage | Face addition |
|---|---|
| S2 Audio I/O | expose mic/playback **amplitude** for the face mouth |
| S4 UI shell | **Face widget** — procedural LVGL face + optional `lv_animimg` sprite layer |
| S5 State machine | accent colour per tier; state fed to the face |
| S7 Polish | face polish |

## Acceptance
- [x] Face renders + animates for all four states (IDLE blink, LISTEN ears, THINK ring, SPEAK mouth) — **built twice** (v1.15.0 procedural, then v1.16.0 skins); remains to be *seen* on hardware.
- [x] Face mouth reacts to playback amplitude while speaking — **built** (`audioPlayAmpPct` → `faceParamsFor` SPEAK mouth; DOT opens the mouth, CHIBI switches jaw frames).
- [x] Black full-screen face mode — **built** (v1.16.0): dashboard chrome removed; the red error banner + a sad face are the only non-face elements.
- [x] Three skins selectable + persisted (`face dot|chibi|emoji`, BOOT tap, NVS `fc`) — **built**.
- [x] `face` module host tests pass (`pio test -e native`) — **272/272 + sanitizer gate**.
- [x] Runs on the board; low RAM/flash footprint — **`pio run` SUCCESS v1.16.0** (RAM 55.8 %, Flash 45.1 %; the +~95 KB flash = the 6 Twemoji emoji frames).
- [x] **Hardware-verified 2026-12-12** on v1.41.2 build 99: every mood checked on the board by the user (idle, asleep + Zs, listen, think, speak + "^^", sad).

## Risks & deferred
| Item | Risk / why deferred |
|---|---|
| Live2D / 3D avatars | Need a renderer the ESP32-S3 can't run → out of scope |
| Lottie (Rlottie) | Large C++ dependency, heavy on ESP32 → deferred |