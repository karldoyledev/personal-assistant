# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history). Keep this a **lean pointer**.

## Current snapshot (2026-12-06, END OF SESSION)
- **Tests:** `pio test -e native` → **274/274 PASS** (22 host suites; art-shape canary now checks the two remaining sprite sets: tamagotchi 7 frames, eyes 10); sanitizer gate `native_san` → **274/274** (clang ASan+UBSan).
- **Build:** `pio run` → **SUCCESS v1.21.0 build 56** (RAM ~56.1% [-0.7 from the prune], Flash ~41.8%), **NOT flashed** (one COM owner; flash is the user's call).
- **Avatar (face) = dot | tamagotchi | eyes (v1.21.0, PRUNED from 8):**
  the user kept only these three and removed retro/ring/anki/bmo/aibo (+ their
  art files). **dot** (procedural disc eyes), **tamagotchi** (sprite, standard
  7-frame mood mapping), **eyes** (sprite, the full-Anki custom-picker skin:
  shape per mood, look-at-you gaze, emotional blink, growing pupils, idle
  wander, talking eyes). **Default = eyes**. **Hardware-verify + HANDOFF
  pending**: the next session builds the SAME Anki emotions/flows into `dot`
  + `tamagotchi` (mirror `eyesFrameFor`).
- **Voice A/B concluded:** Azure `emma` + GCP `Neural2-F` = **natural**; Groq Orpheus (all variants) =
  robotic/slow. Root cause = source voice (slow cadence + low frication), NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Priority Azure → GCP → Groq; Groq PARKED. Board on Azure `emma` (:8001).**
  **No TTS changes for now** (native-Azure default paused).

## What works (verified on hardware)
- **Phase 1 (archived):** S1–S6 hw-verified (S7 unbuilt) · L1–L9 labs done → `docs/archive/`.
- **Phase 2 — Models (routing):** ✅ DONE + HW-VERIFIED (v1.10.4 build 37; `model`/`ask`, tier switching, C1 STT failover chain).
- **Phase 2 — Avatar (face):** ✅ BUILT v7 (v1.21.0: 3 skins = dot | tamagotchi | eyes, host-verified; retro/ring/anki/bmo/aibo PRUNED) — **hw-verify + HANDOFF pending** ("build the same Anki emotions/flows into dot + tamagotchi") → `docs/ROADMAP-face.md`.
- **Hardening — Track C COMPLETE:** A1–A3 + B1/B2 (v1.5.3/v1.5.4) · C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0). Details → STATUS.md hardening table.

## What's left
- **Avatar (face):** **handoff + hardware-verify** (flash b56, then `face dot|tamagotchi|eyes` — the NEXT session first gives `dot` + `tamagotchi` the same Anki emotions/flows as `eyes` (mirror `eyesFrameFor`: shape-per-mood, look-at-you gaze, emotional blink, growing pupils, idle wander, talking eyes); then verify `idle/listen/think/speak` force-states + real-reply mouth + tier accent; user keeps the winner); polish = S7.
- **Hardening:** **A5** leak tripwire + **B5** live regression gate (together), then **B3** canary audit; A4/A6/A7/A8 as effort allows.
- **Voice:** per-tier TTS voices; mic/playback amplitude for the face.
- **Local AI tier:** NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port drifts (COM4↔COM5) and only one owner at a time.
- `docs/face.png` a Cozmo reference photo (proprietary art) — kept out of git; all FOUR new skins (anki/
  tamagotchi/bmo/aibo) are our own art, same "recreated, not copied" treatment.