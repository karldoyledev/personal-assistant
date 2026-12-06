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
  centre). *(The v1.27.0 smile/blush/arch are LVGL glue + the sprite arch —
  the studio still previews the eye poses.)*
- **Tests:** `pio test -e native` → **288/288 PASS** (23 host suites); sanitizer gate `native_san` → **288/288 PASS** (clang ASan+UBSan). (`test_face_sprite` = the 12 v1.27.0 tests incl. the happy-arch pixel test; `test_face` = 25 incl. the 4 new mood tests.)
- **Build:** `pio run` → **SUCCESS v1.27.0** (RAM 55.7%, Flash 41.7% → `build_info/last_build.txt`), **NOT flashed** (one COM owner; flash is the user's call).
- **Avatar (face) = EYES only (v1.27.0): "kawaii + 8 expressive moods".**
  The flat glow-disc robot look (v1.26.0: two FLAT solid-cyan discs
  44,236,250, tuned to the reference photo's ~46,241,250 — no gradient/
  pupil/glint) is KEPT and layered with **3 new moods** — **HAPPY** (closed
  "^^" arch eyes + smile + blush for `kHappyHoldMs`=3.5 s after a reply),
  **SURPRISED** (first 600 ms of LISTEN: extra-wide discs + round "o"),
  **SLEEPY** (60 s quiet IDLE: heavy drooping lids) — plus **kawaii blush
  cheeks** and a per-mood mouth (idle smile arc, delighted smile, "o", thin
  line, bar, true frown on SAD `(180,360)`), and a softer AA glow rim.
  `tools/gen_face_eyes.py` preview updated. **Hardware-verify pending.**
  (v1.25.0 = glossy pupils/glint, superseded · v1.24.0 = flat discs w/o
  animation, superseded · v1.26.0 = flat + animated, superseded by the
  expressive pass.)
- **Voice A/B concluded:** Azure `emma` + GCP `Neural2-F` = **natural**; Groq Orpheus (all variants) =
  robotic/slow. Root cause = source voice (slow cadence + low frication), NOT the chain →
  `docs/ROADMAP-voice.md` §3.3. **Priority Azure → GCP → Groq; Groq PARKED. Board on Azure `emma` (:8001).**
  **No TTS changes for now** (native-Azure default paused).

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
  all other skins PRUNED) — **hw-verify pending** → `docs/ROADMAP-face.md`.
- **Hardening — Track C COMPLETE:** A1–A3 + B1/B2 (v1.5.3/v1.5.4) · C1 (v1.9.0) · C2 (v1.10.0) · C3 (v1.11.0). Details → STATUS.md hardening table.

## What's left
- **Avatar (face):** **hardware-verify the single EYES skin** (flash b64, then watch `idle/listen/think/speak` force-states + the surprised "o" → settled ALERT, a real reply ending in HAPPY "^^" + smile + blush, the SLEEPY doze after ~60 s idle, the idle smile + blush, the true frown on an AI error + tier accent); polish = S7 (optionally strip the surrounding orbit/ring so the screen is only the two eyes).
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
  pupils/glint (too polished → rejected) → v1.26.0 FLAT + fully animated
  → **v1.27.0 kawaii + expressive (kept; idle mouth now a small smile arc,
  blush + HAPPY/SURPRISED/SLEEPY moods added)** — host-verified; hw-verify
  pending.