# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, NEW SESSION)
- **Avatar = ONE skin: EYES as two FLAT solid-cyan GLOW DISCS (v1.26.0, not
  flashed).** The user reversed the v1.25.0 glossy look — "the eyes look too
  polished now with pupils and dont look robotics like most robot personal
  assistants or like docs/face.png". → the pure `src/face_sprite.{h,cpp}`
  renderer paint() now fills each eye with ONE flat colour (44,236,250, tuned
  to the reference photo's measured ~46,241,250): no radial gradient, no
  pupil, no glint. KEPT the sprite animation: **eyelid** for blink/THINK-
  squint/SAD-droop, per-mood vertical squash/width, breathing bob. The **mouth
  bar is also flat cyan now** (kMouthCol) — matches face.png's little cyan bar.
  `tools/gen_face_eyes.py` preview updated. Pose API (`pupilPct`/gaze) kept for
  stability + repaint key but the painter ignores it.
  History: v1.24 flat discs (no animation) rejected → v1.25 glossy (too
  polished) rejected → v1.26 FLAT + fully animated (the ask). Lesson: user
  wants the flat/robotic LOOK *and* sprite ANIMATION, together.
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **Tooling (2026-12-06, no code):** Windows Defender exclusion added for the repo root (~kills the AV-stall theory; AV = Defender, not Bitdefender) + `core.untrackedCache=true`; no firmware change, no version bump.
- **tools (2026-12-06):** NEW **Face Sprite Studio** — `tools/sprite_lab/`
  (mirrors `tools/tts_blazor`): .NET 10 minimal-API + one static page; C# port
  of `poseFor()`/`drawEye()` renders every mood + blink; 6 A/B presets
  (v1.24/v1.25/v1.26…), toggles for flat vs gradient/pupil/glint/colours,
  compare over `docs/face*.png`, **export C++ constants**; run
  `tools/sprite_lab/run_sprite_lab.cmd` → http://localhost:5180.
- **v1.26.0 (not flashed):** Avatar — **EYES back to the ROBOT-ASSISTANT
  look**: flat solid-cyan glow discs via `src/face_sprite.{h,cpp}` (radial
  gradient + pupil + glint REMOVED; eyelid + squash + breathing kept) + the
  mouth bar recoloured to the same flat cyan; `tools/gen_face_eyes.py` +
  `test_render_flat_discs_no_pupil` updated; full native 281/281 + san gate.
  Supersedes the glossy v1.25.0 eyes.
- **v1.25.0 (b61, superseded):** Avatar — EYES rebuilt as glossy sprite-level
  eyes (radial-gradient iris + defined pupil + specular glint + eyelid) +
  animated neutral-white mouth (green mouth + the blue lv_arc knob "mouth-dot"
  removed). User then rejected this as "too polished".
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
0. **HANDOFF — flash + hardware-verify the single EYES skin (v1.26.0).** Watch
   on the board: idle (two FLAT cyan glow discs with a smooth lid blink),
   `listen` (wide discs + LISTEN orbit halo), `think` (half-lid squint + THINK
   ring), `speak` (discs + the flat-cyan mouth bar opening with the playback
   amplitude / a real reply), the sad droop + frown on an AI error, and the
   discreet build-version tag top-left. Confirm the "glossy/pupil/glint" is
   really gone and the eyes read as robotic flat lights.
1. **User taste note:** the reference `docs/face.png` = flat glowing circles
   + a small cyan bar mouth, NO pupils/glint — and the animation (blink/squint/
   droop/voice-mouth) MUST stay. If the colour/look needs tuning, tweak
   `er/eg/eb` in `src/face_sprite.cpp` drawEye + `kMouthCol` in main.cpp;
   `tools/gen_face_eyes.py` previews poses without flashing.
2. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
3. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
4. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): hardware-verify the single EYES skin; optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes.