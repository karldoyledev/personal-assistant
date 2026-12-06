# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, END OF SESSION — handoff)
- **Avatar = ONE skin: EYES as two GLOSSY SPRITE-LEVEL eyes (v1.25.0 build
  61, NOT flashed).** The user rejected the v1.24.0 flat discs — "just
  circles with a flouresant blue colour and a green mouth with the eyes
  moving and the moth not. The mouth has a blue dot at it also! this feels
  far away from ... sprite level animation" — and chose the **Anki/Vector
  style: real sprite frames with defined pupils, shading and per-mood
  animation**. → EYES now = pure `src/face_sprite.{h,cpp}` renderer painting
  two glossy eyes onto a PSRAM `lv_canvas`: radial-gradient iris, **defined
  dark pupil** tracking gaze, specular **glint**, **eyelid** for blink /
  THINK-squint / SAD-droop; only repainted when the pose key changes. The
  green mouth + blue dot are gone: mouth now a neutral-white rounded bar
  that animates in every mood (breathes idle, opens with the voice);
  the blue dot was the **LVGL arc knob** on the smile arc — now hidden.
  Sprite-preview tool `tools/gen_face_eyes.py`. **281/281 native + sanitizer;
  `pio run` SUCCESS v1.25.0 b61 (RAM 55.7%, Flash 41.7%).**
  **Hardware-verify pending** (flash + watch idle/listen/think/speak + a
  real reply's moving mouth/eyes + "no blue dot at the mouth").
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.25.0 (b61, not flashed):** Avatar — **EYES rebuilt as glossy
  sprite-level eyes** (radial-gradient iris + defined pupil tracking gaze +
  specular glint + eyelid blink/squint/droop via a pure `face_sprite` module
  on a PSRAM canvas) **+ animated neutral-white mouth** (green mouth + the
  blue lv_arc knob "mouth-dot" removed); `tools/gen_face_eyes.py` preview;
  **281/281 native + sanitizer**. Supersedes the flat discs of v1.24.0.
- **v1.23.0 (b58, superseded):** Avatar — **discreet build-version tag**
  (small grey label, face top-left, `fwVersionShort()`).
- **v1.22.0 (b57, superseded):** Avatar — **pruned to ONE face: EYES**
  (removed `dot` + `tamagotchi` + their art; the user wants only the default
  blue eyes).
- **v1.21.0 (b56, superseded):** Avatar — **pruned to THREE faces**
  `dot`/`tamagotchi`/`eyes` (removed retro/ring/anki/bmo/aibo + their art);
  default = eyes.
- **v1.20.0 (b55, superseded):** new **`eyes`** skin (full-Anki: two big blue
  eyes, custom `eyesFrameFor` behaviour; 10 frames, generated art).
- **v1.19.0 (b52, superseded):** 4 new RETRO-family skins `anki`/`tamagotchi`/
  `bmo`/`aibo` on one shared sprite canvas.
- **Earlier:** v1.18 (`retro`) · v1.17 (DOT family) · v1.16 (full-screen face) · v1.15 (procedural avatar).

## Immediate next steps (handoff payload)
0. **HANDOFF — flash + hardware-verify the single EYES skin (v1.25.0 b61).**
   Watch on the board: idle (glossy round eyes with a smooth lid blink + gaze
   wander), `listen` (eyes go wide + big pupil + LISTEN orbit halo), `think`
   (half-lid squint + THINK ring + gaze up-right), `speak` (eyes + the
   neutral-white mouth open with the playback amplitude / a real reply), the
   sad droop + frown on an AI error, and the discreet build-version tag
   top-left. Confirm the **green mouth and the blue "mouth dot" are gone**.
   There are no other skins (`face` prints `eyes`; `face <anything else>` is
   rejected). If the user still wants the surrounding mouth/orbit/ring
   removed so the screen is *only* the two eyes, that's a small follow-up in
   `faceMoodCommon`/`createFace`.
1. **User taste note (v1.25.0):** they want **sprite-level eyes with defined
   pupils, shading and per-mood animation** (Anki/Vector style) — NOT the
   flat one-colour discs of v1.24.0 and NOT a blocky 20x20 upscale. Tune the
   `FaceSprite` geometry (iris palette, pupil size, glint) on hardware until
   they like it; `tools/gen_face_eyes.py` previews poses without flashing.
   (Earlier flip-flop: v1.24 wanted no pupils; v1.25 reverses that.)
2. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
3. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
4. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): hardware-verify the single EYES skin; optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes.