# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, END OF SESSION — handoff)
- **Avatar = ONE skin: EYES + a discreet build-version tag (v1.23.0 build 58,
  NOT flashed).** The user said "just concentrate on getting the default
  ...eyes (just blue eyes right and remove everything else)" → **removed `dot`
  + `tamagotchi`** too (v1.22.0). Then "put the version of the build in
  discretel font at the top left" → v1.23.0 adds a small, low-contrast grey
  label in the face's top-left corner showing `fwVersionShort()`. Registry is
  just `FACE_SKIN_EYES = 0` (count 1); EYES is the only/default skin. 274/274
  native + sanitizer; `pio run` SUCCESS v1.23.0 b58 (RAM 55.9%, Flash 41.7%).
  **Hardware-verify pending** (flash + watch idle/listen/think/speak + a real
  reply mouth + the version tag).
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.23.0 (b58, not flashed):** Avatar — **discreet build-version tag**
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
0. **HANDOFF — flash + hardware-verify the single EYES skin (v1.23.0 b58).**
   Watch on the board: idle (calm blink + gaze wander), `listen` (eyes go
   wide, LISTEN orbit halo), `think` (squint + THINK ring), `speak` (talking
   eyes open with playback amplitude / a real reply mouth), the sad droop on
   an AI error, and the discreet build-version tag top-left. The face is now
   just the EYES skin; there are no other skins to switch to (`face` prints
   `eyes`; `face <anything else>` is rejected). If the user wants the
   surrounding mouth/orbit/ring removed so the screen is *only* the two eyes,
   that's a small follow-up in `faceMoodCommon`/`createFace`.
1. **User taste note (v1.22.0):** they now want ONLY the default blue `eyes` —
   dot/tamagotchi are gone too. Do not re-add any pruned skin.
2. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
3. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
4. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): hardware-verify the single EYES skin; optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes.