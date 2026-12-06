# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history). Keep this a **lean pointer**.

## Current snapshot (2026-12-06, END OF SESSION)
- **Tests:** `pio test -e native` → **274/274 PASS** (22 host suites; art-shape canary now checks the one remaining sprite set: eyes 10); sanitizer gate `native_san` → **274/274** (clang ASan+UBSan).
- **Build:** `pio run` → **SUCCESS v1.23.0 build 58** (RAM ~55.9%, Flash ~41.7%), **NOT flashed** (one COM owner; flash is the user's call).
- **Avatar (face) = EYES only (v1.22.0, PRUNED from 3):** the user said "just
  concentrate on getting the default ...eyes (just blue eyes right and remove
  everything else)" → removed `dot` + `tamagotchi` (+ their art). The single
  skin is **eyes** (sprite, the full-Anki custom-picker: shape per mood,
  look-at-you gaze, emotional blink, growing pupils, idle wander, talking
  eyes), and it is the default. **Hardware-verify the EYES skin pending**.
- **Voice A/B concluded:** Azure `emma` + GCP `Neural2-F` = **natural**; Groq Orpheus (all variants) =
  robotic/slow. Root cause = source voice (slow cadence + low frication), NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Priority Azure → GCP → Groq; Groq PARKED. Board on Azure `emma` (:8001).**
  **No TTS changes for now** (native-Azure default paused).

## What works (verified on hardware)
- **Phase 1 (archived):** S1–S6 hw-verified (S7 unbuilt) · L1–L9 labs done → `docs/archive/`.
- **Phase 2 — Models (routing):** ✅ DONE + HW-VERIFIED (v1.10.4 build 37; `model`/`ask`, tier switching, C1 STT failover chain).
- **Phase 2 — Avatar (face):** ✅ BUILT v9 (v1.23.0: ONE skin = **eyes** + a discreet top-left build-version tag, host-verified; dot/tamagotchi/retro/ring/anki/bmo/aibo all PRUNED) — **hw-verify the EYES skin pending** → `docs/ROADMAP-face.md`.
- **Hardening — Track C COMPLETE:** A1–A3 + B1/B2 (v1.5.3/v1.5.4) · C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0). Details → STATUS.md hardening table.

## What's left
- **Avatar (face):** **hardware-verify the single EYES skin** (flash b57, then watch `idle/listen/think/speak` force-states + real-reply mouth + tier accent + sad droop); polish = S7 (optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes).
- **Hardening:** **A5** leak tripwire + **B5** live regression gate (together), then **B3** canary audit; A4/A6/A7/A8 as effort allows.
- **Voice:** per-tier TTS voices; mic/playback amplitude for the face.
- **Local AI tier:** NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port drifts (COM4↔COM5) and only one owner at a time.
- `docs/face.png` a Cozmo reference photo (proprietary art) — kept out of git; all FOUR new skins (anki/
  tamagotchi/bmo/aibo) are our own art, same "recreated, not copied" treatment.