# Progress — what works, what's left, known issues

> **Purpose:** status & milestones — what works, what's left, known issues. Review on resume.
> **Canonical sources (do NOT duplicate):** [`docs/STATUS.md`](../docs/STATUS.md) (current snapshot) ·
> [`docs/CHANGELOG.md`](../docs/CHANGELOG.md) (full history). Keep this a **lean pointer**.

## Current snapshot (2026-12-06, NEW SESSION)
- **Tools:** NEW **Face Sprite Studio** (`tools/sprite_lab/`) mirrors
  `tools/tts_blazor` — .NET 10 minimal-API + one static `index.html`; C# port
  of the firmware `poseFor()`/`drawEye()` (v1.25 glossy + v1.26 flat paths)
  renders every mood + blink, 6 A/B presets, reference overlay over the
  git-ignored `docs/face*.png`, **C++ constants export**; port 5180 via
  `run_sprite_lab.cmd`. Verified live (health/presets/render/contact/blink/
  export/reference all respond; flat eye px = 44,236,250; glossy = pupil at
  centre).
- **Tests:** `pio test -e native` → **281/281 PASS** (23 host suites); sanitizer gate `native_san` → **281/281 PASS** (clang ASan+UBSan). (`test_face_sprite` = the 8 v1.26.0 tests incl. the flat-disc `test_render_flat_discs_no_pupil`.)
- **Build:** `pio run` → **SUCCESS v1.26.0** (RAM/Flash → `build_info/last_build.txt`), **NOT flashed** (one COM owner; flash is the user's call).
- **Avatar (face) = EYES only (v1.26.0): "two FLAT solid-cyan GLOW DISCS".**
  The user reversed the v1.25.0 glossy look ("the eyes look too polished now
  with pupils and dont look robotics like most robot personal assistants or
  like docs/face.png"). → EYES = pure `src/face_sprite.{h,cpp}` painting TWO
  FLAT discs (44,236,250, tuned to the reference photo's measured ~46,241,250):
  **no radial gradient, no pupil, no glint**; KEPT the eyelid (blink / THINK-
  squint / SAD-droop), per-mood squash/width + the breathing bob. The **mouth
  bar is now flat cyan too** (kMouthCol). `tools/gen_face_eyes.py` preview.
  **Hardware-verify the EYES skin pending.** (v1.25.0 = glossy pupils/glint,
  superseded · v1.24.0 = flat discs w/o animation, superseded.)
- **Voice A/B concluded:** Azure `emma` + GCP `Neural2-F` = **natural**; Groq Orpheus (all variants) =
  robotic/slow. Root cause = source voice (slow cadence + low frication), NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Priority Azure → GCP → Groq; Groq PARKED. Board on Azure `emma` (:8001).**
  **No TTS changes for now** (native-Azure default paused).

## What works (verified on hardware)
- **Phase 1 (archived):** S1–S6 hw-verified (S7 unbuilt) · L1–L9 labs done → `docs/archive/`.
- **Phase 2 — Models (routing):** ✅ DONE + HW-VERIFIED (v1.10.4 build 37; `model`/`ask`, tier switching, C1 STT failover chain).
- **Phase 2 — Avatar (face):** ✅ BUILT v10 (v1.26.0: ONE skin = **eyes** =
  two **flat solid-cyan glow discs** (44,236,250 — the robot-personal-
  assistant look of `docs/face.png`, no pupil/gradient/glint) with the
  **eyelid** blink / THINK-squint / SAD-droop + per-mood squash via the pure
  `src/face_sprite.{h,cpp}` module on a PSRAM canvas + a **flat-cyan animated
  mouth bar** + the discreet top-left build-version tag; host-verified; all
  other skins PRUNED) — **hw-verify pending** → `docs/ROADMAP-face.md`.
- **Hardening — Track C COMPLETE:** A1–A3 + B1/B2 (v1.5.3/v1.5.4) · C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0). Details → STATUS.md hardening table.

## What's left
- **Avatar (face):** **hardware-verify the single EYES skin** (flash b63, then watch `idle/listen/think/speak` force-states + a real-reply's moving mouth/eyes + the flat discs' lid blink + tier accent + sad droop); polish = S7 (optionally strip the surrounding mouth/orbit/ring so the screen is only the two eyes).
- **Hardening:** **A5** leak tripwire + **B5** live regression gate (together), then **B3** canary audit; A4/A6/A7/A8 as effort allows.
- **Voice:** per-tier TTS voices; mic/playback amplitude for the face.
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
  pupils/glint (too polished → rejected) → **v1.26.0 FLAT + fully animated
  = the keep** (host-verified; hw-verify pending).