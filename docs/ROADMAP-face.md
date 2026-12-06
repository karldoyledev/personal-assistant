# ROADMAP-face — the assistant's face (post-MVP avatar)

> **Purpose — give the assistant a face.** An animated, procedural **LVGL avatar** on the 2.8" TFT
> that reacts to the assistant's state machine (IDLE / LISTEN / THINK / SPEAK) and to audio amplitude
> while speaking. This is a **display / UI** feature — it is **not AI** (the AI pipeline lives in
> [`ROADMAP-voice.md`](ROADMAP-voice.md) and merely *drives* this face via state + audio amplitude).
>
> **Status:** PLANNED (proposed 2026-11-23) — not built. It is the **Avatar (face)** element of **Phase 2** ([`ROADMAP-phase2.md`](ROADMAP-phase2.md)) and is driven by the voice pipeline (state + amplitude).
> **Current state:** [`STATUS.md`](STATUS.md) · **History:** [`CHANGELOG.md`](CHANGELOG.md) ·
> **Builds on:** the Phase-1 UI/state work — [`archive/ROADMAP-MVP.md`](archive/ROADMAP-MVP.md) (S4 UI shell + S5 state machine) ·
> **Hardware/LVGL rules:** [`FOUNDATION.md`](FOUNDATION.md).

---

## ✅ Status
- **BUILT v5 — THE SKINS ARE dot | retro | ring | anki | tamagotchi | bmo | aibo (v1.19.0 build 52, 2026-12-06).**
  The user reviewed v1.18.0 and asked for two more retro styles — *"I love the
  retro with blue eyes and hate the others as they are not simple or like
  Anki. I want 2 more retro styles, which one is like Anki, or some other
  personal Assistant that already exists (and it retro style)"* — and when
  asked which second look, picked **ALL FOUR**: **anki + tamagotchi + bmo +
  aibo**. All four are **OUR OWN pixel art** in the same blocky RETRO sprite
  family (20x20 grids, 7 animated frames each: IDLE/BLINK/LISTEN/THINK/
  SPEAK1/SPEAK2/SAD, minimal cool-blue palettes) painted on **ONE shared
  160x160 PSRAM canvas** (`src/main.cpp` generic `SpriteSkin` painter):
  - **ANKI** (`face anki`) — the Cozmo look from `docs/face.png` redrawn:
    dark charcoal faceplate, **ASYMMETRIC glowing blue eyes (small left / big
    right)** + smile (a generic motif, not a copy — Anki's art stays
    proprietary; same "recreated, not copied" line as v1.17).
  - **TAMAGOTCHI** (`face tamagotchi`) — 90s digital pet: egg shell +
    antenna (tip glows on LISTEN) + an LCD screen with two big blue eyes.
  - **BMO** (`face bmo`) — boxy game-console pal: square body + antenna +
    dark screen bezel with two big blue eyes + smile.
  - **AIBO** (`face aibo`) — retro robot pup: rounded silver head + dark
    floppy ears + two big close-set glowing eyes.
  The **default face is now `retro`** (the user's favourite). Skin registry
  3 -> 7 (`FACE_SKIN_DOT|RETRO|RING|ANKI|TAMAGOTCHI|BMO|AIBO`, count 7; old
  stored NVS values unchanged); `face <skin>` / BOOT tap / NVS `fc`.
  Host-verified (**274/274** native + sanitizer, incl. a `test_face` canary
  that refuses to ship a malformed pixel grid); `pio run` SUCCESS
  (RAM 56.5%, Flash 41.9%). **Hardware-verify pending** (flash is the user's
  call — one COM owner), then the user keeps the winner.

## How to A/B on the board (after flashing b52)
1. `face` — shows the current skin; `face dot|retro|ring|anki|tamagotchi|bmo|aibo` switches live.
2. BOOT **tap** while IDLE also cycles all seven skins (no serial needed); BOOT hold = talk.
3. `idle` / `listen` / `think` / `speak` force-states show each skin's reactions;
   a real reply drives the mouth; `model echo|atlas|oracle` changes the tier accent.
4. The AI-error banner (on a failed call) also turns the face sad.
5. The chosen skin survives reboot; switch back any time.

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
- [ ] **Hardware-verify pending** (flash b49 + A/B the three skins + the four states + a real reply's mouth + tier accent; user keeps the winner).

## Risks & deferred
| Item | Risk / why deferred |
|---|---|
| Live2D / 3D avatars | Need a renderer the ESP32-S3 can't run → out of scope |
| Lottie (Rlottie) | Large C++ dependency, heavy on ESP32 → deferred |