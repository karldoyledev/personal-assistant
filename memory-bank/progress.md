# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history). Keep this a **lean pointer**.

## Current snapshot (2026-12-06, END OF SESSION)
- **Tests:** `pio test -e native` → **273/273 PASS** (22 host suites); sanitizer gate `native_san` → **273/273 PASS** (clang ASan+UBSan). The `test_face` sprite-art canary is gone (v1.24.0 removed the sprite art).
- **Build:** `pio run` → **SUCCESS v1.24.0 build 59** (RAM ~55.7%, Flash ~41.6%), **NOT flashed** (one COM owner; flash is the user's call).
- **Avatar (face) = EYES only (v1.24.0): "two SMOOTH SOLID-CYAN ROUND disc
  eyes"** — the user said the old sprite eyes "looks boxy" + "bad contrast
  between the white edge and inner blue" and wants the `docs/face.png` look:
  "entirely one colour and roundy with no pupils". → EYES is now two LVGL
  discs, single colour `(40,232,250)` (sampled from face.png), NO pupils / NO
  light edge; per-mood geometry in `faceEyesUpdate()` (round / wide / think-
  squint / talk / sad-droop, gaze wander, smooth blink, talking eyes). The
  whole sprite pipeline was removed (painter, `eyesFrameFor`, 160x160 canvas
  −51 KB, `src/face_eyes_art.h` + `tools/gen_face_eyes.py`).
  **Hardware-verify the EYES skin pending.**
- **Voice A/B concluded:** Azure `emma` + GCP `Neural2-F` = **natural**; Groq Orpheus (all variants) =
  robotic/slow. Root cause = source voice (slow cadence + low frication), NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Priority Azure → GCP → Groq; Groq PARKED. Board on Azure `emma` (:8001).**
  **No TTS changes for now** (native-Azure default paused).

## What works (verified on hardware)
- **Phase 1 (archived):** S1–S6 hw-verified (S7 unbuilt) · L1–L9 labs done → `docs/archive/`.
- **Phase 2 — Models (routing):** ✅ DONE + HW-VERIFIED (v1.10.4 build 37; `model`/`ask`, tier switching, C1 STT failover chain).
- **Phase 2 — Avatar (face):** ✅ BUILT v9 (v1.24.0: ONE skin = **eyes**
  = two smooth solid-cyan round discs, single colour, no pupils/edge per
  `docs/face.png`, + the discreet top-left build-version tag; host-verified;
  all other skins + the sprite pipeline PRUNED) — **hw-verify pending** → `docs/ROADMAP-face.md`.
- **Hardening — Track C COMPLETE:** A1–A3 + B1/B2 (v1.5.3/v1.5.4) · C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0). Details → STATUS.md hardening table.

## What's left
- **Avatar (face):** **hardware-verify the single EYES skin** (flash b59, then watch `idle/listen/think/speak` force-states + real-reply mouth + the round single-colour eyes' smooth blink/gaze + tier accent + sad droop); polish = S7 (optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes).
- **Hardening:** **A5** leak tripwire + **B5** live regression gate (together), then **B3** canary audit; A4/A6/A7/A8 as effort allows.
- **Voice:** per-tier TTS voices; mic/playback amplitude for the face.
- **Local AI tier:** NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port drifts (COM4↔COM5) and only one owner at a time.
- `docs/face.png` is the user's reference PHOTO for the eye look (solid, round,
  single-colour, no pupils) — the EYES skin now matches it via procedural disc
  geometry, not art. Kept out of git (proprietary photo); the eye colour was
  sampled from it (40,232,250).