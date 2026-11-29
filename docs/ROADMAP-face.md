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
- **PLANNED** — nothing built. Face approach decided (below); rendering ships once the Phase-1 MVP + S7 are done.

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
- [ ] Face renders + animates for all four states (IDLE blink, LISTEN ring, THINK dots, SPEAK mouth).
- [ ] Face mouth reacts to playback amplitude while speaking.
- [ ] `face` module host tests pass (`pio test -e native`).
- [ ] Runs on the board; low RAM/flash footprint (LVGL procedural, no big assets).

## Risks & deferred
| Item | Risk / why deferred |
|---|---|
| Live2D / 3D avatars | Need a renderer the ESP32-S3 can't run → out of scope |
| Lottie (Rlottie) | Large C++ dependency, heavy on ESP32 → deferred |