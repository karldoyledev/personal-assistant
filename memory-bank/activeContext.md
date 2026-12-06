# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, END OF SESSION — handoff)
- **Avatar = ONE skin: EYES as two SMOOTH SOLID-CYAN ROUND disc eyes
  (v1.24.0 build 59, NOT flashed).** The user said the old sprite eyes "looks
  boxy" + "bad contrast between the white edge and inner blue" and wants the
  look of `docs/face.png` — "entirely one colour and roundy with no pupils".
  → EYES is now two LVGL discs, single colour `(40,232,250)` (sampled from
  face.png), NO pupils / NO light edge; per-mood geometry in `faceEyesUpdate()`
  (CALM round + gaze-wander, smooth blink squash, LISTEN wide, THINK squint
  up-right, TALK opens with the voice, SAD droop+squash). Removed the whole
  sprite pipeline: `SpriteSkin` painter, `eyesFrameFor`, the 160x160 PSRAM
  canvas (frees 51 KB), `src/face_eyes_art.h` + `tools/gen_face_eyes.py`.
  Registry still `FACE_SKIN_EYES = 0` (count 1). **273/273 native + sanitizer;
  `pio run` SUCCESS v1.24.0 b59 (RAM 55.7%, Flash 41.6%).**
  **Hardware-verify pending** (flash + watch idle/listen/think/speak + a real
  reply mouth + version tag + the round single-colour eyes).
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.24.0 (b59, not flashed):** Avatar — **EYES re-rendered as two smooth
  solid-cyan round discs** (single colour, no pupils/edge, per `docs/face.png`);
  blocky sprite art + canvas removed.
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
0. **HANDOFF — flash + hardware-verify the single EYES skin (v1.24.0 b59).**
   Watch on the board: idle (round single-colour eyes + smooth blink + gaze
   wander), `listen` (eyes go wide + LISTEN orbit halo), `think` (squint +
   THINK ring + gaze up-right), `speak` (eyes open with playback amplitude /
   a real reply mouth), the sad droop on an AI error, and the discreet
   build-version tag top-left. The face is now just the EYES skin (two smooth
   solid-cyan round discs, no pupils/edge); there are no other skins to
   switch to (`face` prints `eyes`; `face <anything else>` is rejected). If
   the user still wants the surrounding mouth/orbit/ring removed so the
   screen is *only* the two eyes, that's a small follow-up in
   `faceMoodCommon`/`createFace`.
1. **User taste note (v1.24.0):** they want NO pupils, NO light/white edge,
   ONE colour, round eyes — the `docs/face.png` look. Do not re-apply the
   sprite art or a 3-tone palette. (Earlier: only the default eyes; dot/
   tamagotchi are gone too.)
2. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
3. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
4. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): hardware-verify the single EYES skin; optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes.