# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history). Keep this a **lean pointer**.

## Current snapshot (2026-12-06, END OF SESSION)
- **Tests:** `pio test -e native` → **281/281 PASS** (23 host suites); sanitizer gate `native_san` → **281/281 PASS** (clang ASan+UBSan). (`test_face_sprite` = the 8 new v1.25.0 tests.)
- **Build:** `pio run` → **SUCCESS v1.25.0 build 61** (RAM ~55.7%, Flash ~41.7%), **NOT flashed** (one COM owner; flash is the user's call).
- **Avatar (face) = EYES only (v1.25.0): "two GLOSSY SPRITE-LEVEL eyes".**
  The user rejected the v1.24.0 flat discs ("just circles with a flouresant
  blue colour and a green mouth ... The mouth has a blue dot at it also! this
  feels far away from ... sprite level animation") and chose the **Anki/Vector
  style: real sprite frames with defined pupils, shading and per-mood
  animation**. → EYES = pure `src/face_sprite.{h,cpp}` painting two glossy
  eyes onto a PSRAM `lv_canvas`: **radial-gradient iris + defined pupil
  tracking gaze + specular glint + eyelid** for blink/THINK-squint/SAD-droop;
  repainted only on pose change. The mouth is now a **neutral-white rounded
  bar that animates in every mood** (the green mouth + the blue lv_arc knob
  "mouth dot" are gone). Sprite-preview tool `tools/gen_face_eyes.py`.
  **Hardware-verify the EYES skin pending.** (v1.24.0 was two flat
  single-colour discs, superseded.)
- **Voice A/B concluded:** Azure `emma` + GCP `Neural2-F` = **natural**; Groq Orpheus (all variants) =
  robotic/slow. Root cause = source voice (slow cadence + low frication), NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Priority Azure → GCP → Groq; Groq PARKED. Board on Azure `emma` (:8001).**
  **No TTS changes for now** (native-Azure default paused).

## What works (verified on hardware)
- **Phase 1 (archived):** S1–S6 hw-verified (S7 unbuilt) · L1–L9 labs done → `docs/archive/`.
- **Phase 2 — Models (routing):** ✅ DONE + HW-VERIFIED (v1.10.4 build 37; `model`/`ask`, tier switching, C1 STT failover chain).
- **Phase 2 — Avatar (face):** ✅ BUILT v9 (v1.25.0: ONE skin = **eyes** =
  two **glossy sprite-level eyes** — radial-gradient iris, defined pupil
  tracking gaze, specular glint, eyelid blink/squint/droop — via the pure
  `src/face_sprite.{h,cpp}` module on a PSRAM canvas + an **animated
  neutral-white mouth** + the discreet top-left build-version tag;
  host-verified; all other skins PRUNED) — **hw-verify pending** → `docs/ROADMAP-face.md`.
- **Hardening — Track C COMPLETE:** A1–A3 + B1/B2 (v1.5.3/v1.5.4) · C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0). Details → STATUS.md hardening table.

## What's left
- **Avatar (face):** **hardware-verify the single EYES skin** (flash b61, then watch `idle/listen/think/speak` force-states + a real-reply's moving mouth/eyes + the glossy eyes' lid blink/gaze + tier accent + sad droop + "no blue dot at the mouth"); polish = S7 (optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes).
- **Hardening:** **A5** leak tripwire + **B5** live regression gate (together), then **B3** canary audit; A4/A6/A7/A8 as effort allows.
- **Voice:** per-tier TTS voices; mic/playback amplitude for the face.
- **Local AI tier:** NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port drifts (COM4↔COM5) and only one owner at a time.
- `docs/face.png` is the user's reference PHOTO for the eye look; kept out of
  git (proprietary). The v1.24.0 flat one-colour discs matched its colour
  (40,232,250) but the user rejected that look and **v1.25.0 reversed to
  sprite-level glossy eyes with pupils/shading/glint** (Anki/Vector style).