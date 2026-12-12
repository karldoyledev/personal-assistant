# STATUS — where the project is right now

> **Single source of truth for current state.** The plan files point here instead of repeating
> status. Keep this file current whenever state changes; append the *why/what-happened* to
> [`CHANGELOG.md`](CHANGELOG.md) · project-wide rules/hardware/tooling → [`FOUNDATION.md`](FOUNDATION.md).
>
> **Active plan:** [`ROADMAP.md`](ROADMAP.md) (started fresh 2026-12-12; the older roadmaps are in [`archive/`](archive/README.md)).
>
> **Phase 1 is archived** → [`archive/`](archive/README.md).

---

## Snapshot (2026-12-12)

| Track | State |
|---|---|
| **Plan** | [`ROADMAP.md`](ROADMAP.md) — new, no items yet |
| **Phase 1 — labs + MVP (ARCHIVED)** | S0–S6 built (S1–S6 hw-verified; S7 unbuilt) · L1–L9 done → [`archive/README.md`](archive/README.md) |
| **Tests** | `pio test -e native` → **352/352 PASS** · **ASan+UBSan gate** (`tools\\test_native_san.ps1`) → **352/352 PASS** |
| **Build** | **Current: v1.42.1 build 102** — `pio run` SUCCESS (RAM 55.8%, Flash 44.2%), **flashed 2026-12-12**, smoke test 16/16. Live leak gate still needs a clean run on this version (Groq TTS rate limit, HTTP 429). *Earlier face history:* `pio run` -> **SUCCESS v1.27.1 build 65** (RAM ~55.7%, Flash ~41.7%, **NOT flashed** 2026-12-06). **Avatar = FULL-SCREEN FACE MODE**: black screen + one face + red error banner; dashboard chrome removed; **ONE face - `eyes`** (BOOT tap / NVS `fc`; the only skin): **v1.27.0/1 = the kawaii expressive look** — the two FLAT solid-cyan GLOW DISCS (no pupil / gradient / glint; measured eye ~46,241,250, softer AA glow rim now) with the eyelid for blink/THINK-squint/SAD-droop, per-mood squash, breathing bob, PLUS **three new moods**: **HAPPY** "^^" arch eyes + a big smile + the blush for ~3.5 s after a reply, **SURPRISED** wide discs + a round "o" mouth for the first 0.6 s of LISTEN, **SLEEPY** heavy droopy lids after ~60 s quiet IDLE; **kawaii touches**: soft pink **blush cheeks** (CALM/HAPPY/SURPRISED/ALERT) + the mouth now morphs per mood (small breathing SMILE in idle, parted on LISTEN, "o" on SURPRISE, voice-width on TALK, true FROWN on SAD). v1.27.1 fixed a **layering bug found pre-flash**: the opaque eyes canvas was created AFTER the mouth/blush/orbit widgets and would have hidden them — the canvas is now the base layer. (v1.26.0 flat discs, only 5 moods — superseded. v1.25.0 glossy eyes — "too polished", superseded. v1.24.0 unanimated discs, superseded. Prior v1.14.1 b46 **FLASHED + live-tested**.) **Voice A/B concluded:** Groq Orpheus = robotic/slow; **Azure `emma` + GCP `Neural2-F` = natural** - root cause = source voice render, NOT the chain - [`ROADMAP-voice.md`](archive/ROADMAP-voice.md) 3.3. **Groq PARKED; Azure `emma` (:8001).** Prior flashes: v1.11.2 b42 / v1.13.0 b44 / v1.14.0 b45. **Next (paused):** native Azure default; board on Azure `emma` (:8001 proxy). |
| **Architecture ref** | [`STT-TTS-PIPELINE.md`](STT-TTS-PIPELINE.md) — STT→LLM→TTS wire-format (chunked-TE, multipart, WAV quirks) |

---

## What is built

| Part | State | Reference |
|---|---|---|
| **Avatar (face)** | Hardware-verified 2026-12-12 (v1.41.2): one full-screen face, all moods, live tuning from the Face Sprite Studio | [`archive/ROADMAP-face.md`](archive/ROADMAP-face.md) |
| **Voice** | Speech-to-text → answer → speech works on the board; TTS chain Azure → GCP → Groq; long answers are spoken in parts | [`STT-TTS-PIPELINE.md`](STT-TTS-PIPELINE.md) · [`archive/ROADMAP-voice.md`](archive/ROADMAP-voice.md) |
| **Models (routing)** | Hardware-verified 2026-11-29 (v1.10.4): echo / atlas / oracle tiers, by command or spoken name, with failover | [`archive/ROADMAP-models.md`](archive/ROADMAP-models.md) |
| **Safety nets** | ASan/UBSan gate, canary test for every writer (`test/README`), heap checks, live leak gate (`tools/live_gate.py`) | [`archive/ROADMAP-hardening.md`](archive/ROADMAP-hardening.md) |

---

## Phase 1 (archived) — record only

> Phase 1 is no longer active. Full history in [`archive/README.md`](archive/README.md).

| Area | State | Where |
|---|---|---|
| Learning labs | L1–L9 done & approved · L10 (SD/BLE) optional, not started | [`archive/ROADMAP-lessons.md`](archive/ROADMAP-lessons.md) + `archive/lessons/` |
| MVP build | S0–S6 built (S1–S6 hw-verified) · S7 (Polish) unbuilt | [`archive/ROADMAP-MVP.md`](archive/ROADMAP-MVP.md) + `archive/assistant/` |

---

## Tools

| Tool | Where | Used for |
|---|---|---|
| `tools/serial_capture.py` | tools/ | scripted/automated serial capture (L1) |
| `tools/echo_server.py` | tools/ | LAN AI server for keyless pipeline testing (STT/LLM/TTS endpoints) |
| `tools/test_native_san.ps1` | tools/ | **ASan + UBSan host-suite gate** → `pio test -e native_san` (llvm-mingw clang; dev rule §1.6 / ROADMAP-hardening B2) |
| `tools/sprite_lab/` | tools/sprite_lab/ | **Face Sprite Studio** — zero-firmware face-art iteration: renders the EYES face's **9 moods** (incl. HAPPY "^^" arch, SURPRISED, SLEEPY), blush + per-mood mouths + expression knobs (glow/rim softness, blush colour/opa/size, smile scale, arch peak/thickness), A/B presets vs `docs/face*.png`, **exports the C++ constants** 1:1. Run `tools/sprite_lab/run_sprite_lab.cmd` → http://localhost:5180 |
| `tools/live_gate.py` | tools/ | **live leak + regression gate** (hardening A5 + B5): warm-up + 3 full voice cycles on the board, ~5 min, uses real AI requests; `--selftest` / `--analyze <log>` need no board |
| `tools/azure_tts_proxy.py` | tools/ | OpenAI-shaped `/v1/audio/speech` → **Azure Speech SSML** (16 kHz board-ready out); lets the board use Azure neural TTS with no firmware change (`apitts http://<pc>:8001/v1`, `voice emma`) |
| `tools/gcp_tts_proxy.py` | tools/ | same proxy trick for **Google Cloud TTS** (`text:synthesize`, LINEAR16 16 kHz board-ready out; voice aliases + WAV passthrough/wrap); `apitts http://<pc>:8002/v1`, `voice en-US-Neural2-F` (or `neural2f`). Mirror of the Azure proxy |
| `tools/groq_tts_proxy.py` | tools/ | **Groq-Orpheus 2× A/B tool**: OpenAI-shaped `/v1/audio/speech` → live Groq render → **phase-vocoder pitch-preserving time-stretch** (`--speed 2.0` default) → 16 kHz WAV. Answers "is Groq only wrong because it's slow?" (`apitts http://<pc>:8003/v1`, `voice troy`, `ttshint none`). numpy required |
| `tools/tts_blazor/TtsPersonaLab` | tools/tts_blazor/ | TTS Persona Lab — server-side TTS/STT/LLM proxy + A/B + self-tests (Voice element) |

---

## Next actions

See [`ROADMAP.md`](ROADMAP.md).

Detailed history → [`CHANGELOG.md`](CHANGELOG.md) · start here → [`README.md`](README.md)

