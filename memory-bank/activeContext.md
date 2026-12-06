# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, END OF SESSION — handoff)
- **Avatar PRUNED to 3 skins: dot | tamagotchi | eyes (v1.21.0 build 56,
  NOT flashed).** The user kept only `dot` + `tamagotchi` (+ the full-Anki
  `eyes`) and asked to **remove all other faces** and hand off to build the
  same Anki emotions/flows into `dot` + `tamagotchi`. v1.21.0 removed
  retro/ring/anki/bmo/aibo + their art (`face_{retro,anki,bmo,aibo}_art.h`
  deleted); registry is now `FACE_SKIN_DOT|TAMAGOTCHI|EYES` (count 3,
  renumbered 0..2), **default = eyes**. 274/274 native + sanitizer; `pio run`
  SUCCESS v1.21.0 b56 (RAM 56.1%, Flash 41.8%). **Hardware-verify pending**
  after the handoff builds the dot/tamagotchi emotions.
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.21.0 (b56, not flashed):** Avatar — **pruned to THREE faces**
  `dot`/`tamagotchi`/`eyes` (removed retro/ring/anki/bmo/aibo + their art);
  default = eyes.
- **v1.20.0 (b55, superseded):** new **`eyes`** skin (full-Anki: two big blue
  eyes, custom `eyesFrameFor` behaviour; 10 frames, generated art).
- **v1.19.0 (b52, superseded):** 4 new RETRO-family skins `anki`/`tamagotchi`/
  `bmo`/`aibo` on one shared sprite canvas.
- **Earlier:** v1.18 (`retro`) · v1.17 (DOT family) · v1.16 (full-screen face) · v1.15 (procedural avatar).

## Immediate next steps (handoff payload)
0. **HANDOFF — build the SAME Anki emotions/flows into `dot` + `tamagotchi`,
   exactly as `eyes` does.** Model on `eyesFrameFor()` (`src/main.cpp` +
   `src/face_eyes_art.h`) — the behavioural repertoire: shape per mood
   (round / listen-wide / think-squint / talk / sad-droop), "looking at you"
   centred gaze, emotional blink (slow in calm / quick in alert), growing
   pupils when listening, idle gaze-wander, talking eyes by playback
   amplitude.
   - **TAMAGOTCHI** (sprite skin, currently the standard 7-frame mood mapping
     in `spriteFrameFor`): add more frames to `face_tamagotchi_art.h` and give
     `kSpriteTamagotchi` a custom `frameFor = tamagotchiFrameFor` implementing
     the same behaviour.
   - **DOT** (procedural, no sprite canvas): extend `faceDotUpdate()` (and its
     eye widgets) to render the same Anki mood shapes/gaze/blink/pupil.
   Then flash + hardware-verify all three (the user keeps the winner).
1. **User taste note:** they like `dot` + `tamagotchi` (+ `eyes`); only these
   three faces remain — do not re-add pruned skins.
2. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
3. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
4. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): the next session gives dot + tamagotchi the EYES-style Anki emotions; the user picks winners after hardware-verify.