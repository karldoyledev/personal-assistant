# Active Context — current work focus

> **Purpose:** where the project is right now — current focus, recent changes, next steps.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current state) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history) ·
> [`docs/ROADMAP-voice.md`](../docs/ROADMAP-voice.md) §3.3 (voice A/B research).
> Keep this file a **lean pointer**. On handoff: refresh "Current focus", add a one-liner per version to
> "Recent changes", leave "Immediate next steps" as the payload for the next task.

## Current focus (2026-12-12, v1.42.0 build 100)

- **Hardening track.** A8 (lowest-ever free heap/PSRAM in `info` + boot banner) is DONE in
  `src/main.cpp` `printBootInfo()`; host + sanitizer 326/326, flashed + hw-verified 2026-12-12.
- **Face is DONE**, hardware-verified 2026-12-12 (v1.41.2 build 99). Live tuning from the Face Sprite
  Studio (`tools/sprite_lab/`) needs no reflash.
- **Voice:** native TTS provider chain Azure → GCP → Groq (v1.36.0); long answers are spoken in parts (v1.40.0).

## Recent changes (one line per item; detail → CHANGELOG.md)
- **v1.42.0 (b100, hw-verified):** `info`/boot banner show `Min heap` + `Min PSRAM` since boot (A8).
- **v1.41.0–v1.41.2 (b99, hw-verified):** idle face sleeps with floating Zs, no bobbing; THINK glances + quizzical brows.
- **v1.40.0–v1.40.1:** long answers play in full, spoken in parts (`tts_chunk`).
- **v1.36.0–v1.39.2:** TTS provider chain, live face tuning, kawaii redesign, TTS crash + 24 kHz fixes.
- **v1.28.0–v1.35.0:** face presets (JSON/NVS), brows, mouth and THINK pose tuning.
- **v1.27.1 (b65, not flashed):** fix — the EYES avatar **layering bug** (the
  opaque eyes canvas was created after the mouth/blush/orbit widgets and was
  going to hide them; canvas is now the base layer, created first). Found
  pre-flash. Pure modules untouched (288/288 native + san still green).
- **tools (2026-12-06): Face Sprite Studio upgraded to the v1.27 Kawaii face**
  — 9 moods (HAPPY "^^" arch, SURPRISED, SLEEPY), blush + per-mood mouths
  (smile/"o"/bar/frown), expression knobs (glow/rim softness, blush
  colour/opa/size, smile scale, arch peak/thickness), example presets
  (soft glow / cheeky blush / robot minimal), 3x3 contact sheet, export now
  emits the v1.27 constants. dotnet build clean + JSON APIs pixel-verified.
  **This studio is now the decision screen — no more flash-and-loop.**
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
1. **A5 + B5 together:** live gate script (extend `tools/smoke_test.ps1` or new `tools/live_gate.ps1`).
   Compare `Free heap` / `Free PSRAM` before and after 3 full cycles (within ~2 KB). Do NOT use the `Min`
   lines for that: they only fall. Take the baseline AFTER the first full cycle: ~290 KB PSRAM stays in
   use after a smoke run (cause unchecked; numbers → CHANGELOG v1.42.0). Include a multi-part answer (v1.40.0 allocates per part).
2. **B3** canary audit, then A4 / A6 / A7 → `docs/ROADMAP-hardening.md`.
3. **Voice:** per-tier TTS voices; mic amplitude for the face.
4. **Local AI tier** (once a Raspberry Pi is available).

## Open decisions
- Azure/GCP native STT need adapters (not OpenAI-compatible) — deferred to Voice element.
- OpenRouter `:free` LLM rotation + paid backup stay Persona-Lab/Voice scope (C3 deferral).
- Local AI tier (Pi) **not started** — no Raspberry Pi yet.