# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history). Keep this a **lean pointer**.

## Current snapshot (2026-12-12, v1.42.0 build 100)
- **Tests:** `pio test -e native` and the ASan/UBSan gate → **326/326 PASS**.
- **Build:** `pio run` SUCCESS (RAM 55.8%, Flash 44.2%). **Not flashed yet**; last hardware-verified = v1.41.2 build 99.
- **Face:** done and hardware-verified. Design changes go through the Face Sprite Studio first, then firmware.
- **Voice:** native TTS chain Azure → GCP → Groq; long answers spoken in parts.
- **Hardening:** A8 built (v1.42.0), board check pending; A5 + B5 next.

## What works (verified on hardware)
- **Phase 1 (archived):** S1–S6 hw-verified (S7 unbuilt) · L1–L9 labs done → `docs/archive/`.
- **Phase 2 — Models (routing):** ✅ DONE + HW-VERIFIED (v1.10.4 build 37; `model`/`ask`, tier switching, C1 STT failover chain).
- **Phase 2 — Avatar (face):** ✅ BUILT v11 (v1.27.0: ONE skin = **eyes** =
  two **flat solid-cyan glow discs** (44,236,250 — the robot-personal-
  assistant look of `docs/face.png`, no pupil/gradient/glint) with the
  **eyelid** blink / THINK-squint / SAD-droop + per-mood squash via the pure
  `src/face_sprite.{h,cpp}` module on a PSRAM canvas + the **kawaii
  expressive layer**: three new moods (HAPPY "^^" arch + smile + blush ~3.5 s
  after a reply, SURPRISED wide + "o" at LISTEN start, SLEEPY heavy lids
  after 60 s idle) + **blush cheeks** + a per-mood mouth (idle smile arc /
  true frown on SAD) + the discreet top-left build-version tag; host-verified;
  all other skins PRUNED) — **superseded by the v1.38–v1.41 redesign, hw-verified 2026-12-12** → `docs/ROADMAP-face.md`.
- **Hardening — Track C COMPLETE:** A1–A3 + B1/B2 (v1.5.3/v1.5.4) · C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0). Details → STATUS.md hardening table.

## What's left
- **Hardening:** flash + check **A8**; **A5** leak check + **B5** live regression gate (together); **B3** canary audit; A4/A6/A7 as effort allows.
- **Voice:** per-tier TTS voices; mic amplitude for the face.
- **Local AI tier:** NOT STARTED (needs Raspberry Pi).

## Known issues / notes
- **Tooling / git hygiene (2026-12-06):** machine's active AV is **Windows Defender**
  (not Bitdefender) → **Defender exclusion added** for the repo root
  (`Add-MpPreference -ExclusionPath 'C:\Users\karle\Documents\PlatformIO\Projects\ESP32-Display'`)
  to kill the AV-stall-on-git-pipes theory; `core.untrackedCache=true` set. Keep git
  output out of PowerShell pipes (`| Out-String` / `| Select-Object`) when unneeded;
  use `git --no-pager`. No repo code changed by this.
- Azure/GCP native STT are **not** OpenAI-compatible → need adapters (deferred to Voice element).
- USB-powered board: TLS spikes can cause brownout → `WiFi.setSleep(false)`, RTC crash sentinel, reset-reason banner.
- COM port drifts (COM4↔COM5) and only one owner at a time.
- `docs/face.png` is the user's reference PHOTO for the face look; kept out of
  git (proprietary). It shows a robot personal assistant with **two FLAT
  solid-cyan circular eyes (measured ~40-46,230-241,236-250) + a small cyan
  bar mouth — NO pupils / glint / gradient**. The user's A/B path: v1.24 flat
  discs (matched the colour but NO animation → rejected) → v1.25 glossy
  pupils/glint (too polished → rejected) → v1.26.0 FLAT + fully animated
  → **v1.27.0 kawaii + expressive (kept; idle mouth now a small smile arc,
  blush + HAPPY/SURPRISED/SLEEPY moods added)** — superseded by the v1.38–v1.41 redesign (hw-verified).
