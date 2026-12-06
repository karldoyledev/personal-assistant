# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-06, NEW SESSION)
- **Avatar = ONE skin: EYES, now KAWAII + 8 EXPRESSIVE MOODS (v1.27.0,
  not flashed).** User ask was "Better_cuter_view_with_expressions"; they
  picked **"Make it cuter with kawaii touches and add the other moods to
  it too."** The flat glow-disc robot look they chose (v1.26.0, no
  pupil/gradient/glint) is KEPT, and layered on top:
  - **3 NEW moods** (pure `face.{h,cpp}`): **HAPPY** ("^^" closed-arch eyes
    drawn by the pure `FaceSprite` painter via new `Params.eyeStyle=1` +
    a big smile + blush, held `kHappyHoldMs`=3.5 s after a reply — glue
    sets `g_faceHappyUntil` at both EF_PLAYBACK_DONE spots), **SURPRISED**
    (first `kSurpriseMs`=600 ms of LISTEN: extra-wide discs squash 128 +
    round "o" mouth), **SLEEPY** (IDLE after `kSleepyIdleMs`=60 s: heavy
    lids, openPct<=32). `sad` still wins over all.
  - **KAWAII touches** (main.cpp glue): soft pink **blush cheeks**
    (`kBlushCol` 255,138,160 @ opa110) on CALM/HAPPY/SURPRISED/ALERT,
    pulsing with breath; the mouth morphs per mood — idle small **smile
    arc**, delighted big smile, "o", thin line (SLEEPY), bar (ALERT/THINK/
    TALK), and the SAD mouth is now a **true frown** `bg_angles(180,360)`
    (LVGL sweeps clockwise, 0°=3 o'clock/90°=bottom; the old "frown"
    (25,155) was actually a belly arc; smile = (0,180)).
  - Discs got a softer AA rim (`soft` 0.24) = gentle glow edge.
  History: v1.24 flat (frozen) → v1.25 glossy (too polished) → v1.26 flat +
  animated (keep) → v1.27.0 kawaii + expressive.
- **Voice A/B = CONCLUSION (prior):** Azure `emma` + GCP `Neural2-F` sound **natural**; every
  Groq Orpheus variant is robotic/slow. Root cause = source voice render, NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Groq PARKED; priority Azure → GCP → Groq.** Board on Azure `emma`
  (:8001 proxy). **User wants NO more TTS changes for now** — native-Azure default (ask #3) paused.

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.27.0 (b64, not flashed):** Avatar — **kawaii + 8 expressive moods**:
  HAPPY "^^" arch eyes + smile + blush ~3.5 s after a reply, SURPRISED
  extra-wide + round "o" at LISTEN start, SLEEPY heavy lids after 60 s idle,
  blush cheeks, per-mood mouth (idle smile arc / "o" / true frown on SAD),
  softer AA glow rim; `face_sprite` `eyeStyle`, `face` constants, tests
  **288/288 native + san**, `gen_face_eyes.py` preview updated.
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
0. **HANDOFF — flash + hardware-verify the single EYES skin (v1.27.0 b64).**
   Watch on the board: idle (two FLAT cyan glow discs, soft rim, small
   breathing *smile* + gentle pink *blush* + smooth lid blink), `listen`
   (SURPRISED: extra-wide discs + round "o" for ~0.6 s, then ALERT wide +
   LISTEN orbit halo), `think` (half-lid squint + THINK ring), `speak`
   (discs + voice-width mouth bar), a REAL reply ending in ~3.5 s of
   "^^" arch eyes + big smile + blush, ~60 s of quiet IDLE = SLEEPY heavy
   dozing lids, and on an AI error the sad droop + a TRUE frown + red
   banner. Confirm blush is soft (not neon) and the version tag top-left.
1. **User taste note:** the reference `docs/face.png` = flat glowing circles
   + a small cyan bar mouth, NO pupils/glint — and the animation + the new
   expressions MUST stay. Tune knobs: `er/eg/eb` + `soft` in
   `src/face_sprite.cpp` drawEye, `kMouthCol`/`kBlushCol` in main.cpp, and
   the kawaii timings `Face::kHappyHoldMs/kSurpriseMs/kSleepyIdleMs` in
   `src/face.h`; `tools/gen_face_eyes.py` previews poses without flashing.
   If a mood mouth shape looks off on the panel, the smile/frown arc halves
   are `bg_angles(0,180)` / `(180,360)` in main.cpp `faceMoodCommon`.
2. **A5/B5 (hardening):** leak tripwire + live regression gate together (then **B3** canary audit; A6/A7/A8 as effort allows).
3. **Voice:** per-tier TTS voices; expose mic amplitude for the face (playback amplitude already exposed).
4. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.
- Avatar polish (S7): hardware-verify the single EYES skin; optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes.