# STATUS — where the project is right now



> **Single source of truth for current state.** The plan files point here instead of repeating

> status. Keep this file current whenever state changes; append the *why/what-happened* to

> [`CHANGELOG.md`](CHANGELOG.md) · project-wide rules/hardware/tooling → [`FOUNDATION.md`](FOUNDATION.md).

>

> **Active plan:** Phase 2 (the elements) → [`ROADMAP-phase2.md`](ROADMAP-phase2.md), plus the

> **cross-cutting hardening track** (memory safety + test gaps) → [`ROADMAP-hardening.md`](ROADMAP-hardening.md).

> **Phase 1 is archived** → [`archive/`](archive/README.md).



---



## Snapshot (2026-11-29)



| Track | State |

|---|---|

| **Phase 2 — the elements (ACTIVE)** | **Models (routing) = BUILT + HW-VERIFIED** (registry + tier switching + C1 failover proven live on the board; end-to-end provider calls blocked by a network-side port-443 refusal at verify time) · **Avatar** planned · **Voice** researched (Groq primary, free) · **Pi local** not started |

| **Hardening — review follow-ups (ACTIVE)** | **A1–A3 + B1 shipped** (v1.5.3: two memory bugs fixed · v1.5.4: host-tested chunked de-chunker + heap-integrity gates) · **B2 ASan/UBSan gate shipped** (dev-tooling, **222/222**) · **C1 failover wired v1.9.0** (STT groq→azure→gcp + LLM/TTS classify, `allowPaid=false` gate) · **C2 spoken-name routing v1.10.0** (`name_extractor` wired; "atlas, …" routes one question) · **C3 mid-pipeline failover policy v1.11.0** (THINK budget guard −929 + session cooldowns cleared on success) — **Track C COMPLETE** → [`ROADMAP-hardening.md`](ROADMAP-hardening.md) |

| **Phase 1 — labs + MVP (ARCHIVED)** | S0–S6 built (S1–S6 hw-verified; S7 unbuilt) · L1–L9 done → [`archive/README.md`](archive/README.md) |

| **Tests** | `pio test -e native` → **288/288 PASS** (23 host suites) · **ASan+UBSan gate** (`tools\\test_native_san.ps1`) → **288/288 PASS** |

| **Build** | `pio run` -> **SUCCESS v1.27.1 build 65** (RAM ~55.7%, Flash ~41.7%, **NOT flashed** 2026-12-06). Sources now at **v1.29.0** (eyebrows/ANGRY mood, elongated eyes, semi-circle smile, blush off by default) — **rebuild pending**; build number assigned by `tools/version_gate.py` on `pio run`. **Avatar = FULL-SCREEN FACE MODE**: black screen + one face + red error banner; dashboard chrome removed; **ONE face - `eyes`** (BOOT tap / NVS `fc`; the only skin): **v1.27.0/1 = the kawaii expressive look** — the two FLAT solid-cyan GLOW DISCS (no pupil / gradient / glint; measured eye ~46,241,250, softer AA glow rim now) with the eyelid for blink/THINK-squint/SAD-droop, per-mood squash, breathing bob, PLUS **three new moods**: **HAPPY** "^^" arch eyes + a big smile + the blush for ~3.5 s after a reply, **SURPRISED** wide discs + a round "o" mouth for the first 0.6 s of LISTEN, **SLEEPY** heavy droopy lids after ~60 s quiet IDLE; **kawaii touches**: soft pink **blush cheeks** (CALM/HAPPY/SURPRISED/ALERT) + the mouth now morphs per mood (small breathing SMILE in idle, parted on LISTEN, "o" on SURPRISE, voice-width on TALK, true FROWN on SAD). v1.27.1 fixed a **layering bug found pre-flash**: the opaque eyes canvas was created AFTER the mouth/blush/orbit widgets and would have hidden them — the canvas is now the base layer. (v1.26.0 flat discs, only 5 moods — superseded. v1.25.0 glossy eyes — "too polished", superseded. v1.24.0 unanimated discs, superseded. Prior v1.14.1 b46 **FLASHED + live-tested**.) **Voice A/B concluded:** Groq Orpheus = robotic/slow; **Azure `emma` + GCP `Neural2-F` = natural** - root cause = source voice render, NOT the chain - [`ROADMAP-voice.md`](ROADMAP-voice.md) 3.3. **Groq PARKED; Azure `emma` (:8001).** Prior flashes: v1.11.2 b42 / v1.13.0 b44 / v1.14.0 b45. **Next (paused):** native Azure default; board on Azure `emma` (:8001 proxy). |

| **Architecture ref** | [`STT-TTS-PIPELINE.md`](STT-TTS-PIPELINE.md) — STT→LLM→TTS wire-format (chunked-TE, multipart, WAV quirks) |



---



## Phase 2 — element status (the active roadmap)



| Element | Roadmap | State | Next |

|---|---|---|---|

| **Avatar (face)** | [`ROADMAP-face.md`](ROADMAP-face.md) | **BUILT** (v1.29.0, 2026-12-06) - full-screen black + **ONE face** (`eyes`: two **flat solid-cyan glow discs** — the robot-personal-assistant look of `docs/face.png`, no pupil/gradient/glint, soft AA glow rim — with eyelid blink/THINK-squint/SAD-droop + per-mood squash + **three extra moods**: **HAPPY** "^^" arch + smile + blush ~3.5 s after a reply, **SURPRISED** wide + round "o" at LISTEN start, **SLEEPY** heavy lids after 60 s quiet IDLE; **kawaii blush cheeks**, morphing mouth per mood: idle smile / parted / "o" / voice-width / true frown on SAD) + BOOT tap + NVS `fc`; **default = eyes**. **v1.29.0:** added manipulatable **eyebrows** (new **ANGRY** mood = inner brows slant down + thick + frown; per-mood brow height/slant/curve/thickness/enable, preset-storable), default eyes more **elongated** (calm squash 102→120 like `docs/face.png`), fuller **semi-circle smile** (calm 46×24, happy 70×35), and **blush off by default** (`blushOpa=0`, mechanism kept re-enableable via preset). | **hardware-verify after flash**: idle smile + **no blush** + smooth lid blink + neutral brows; `listen` surprised "o" + wide eyes then settles; `think` squint; `speak` voice mouth; a REAL reply ends ~3.5 s of "^^" + smile (+blush only if re-enabled); ~60 s quiet IDLE dozes; AI error = droop + true frown; **studio → Export → paste kDefaultSettings patch → rebuild → flash** sets the baked-in default, or `facepreset save/load/current` switches looks in NVS without rebuilding |

| **Voice** | [`ROADMAP-voice.md`](ROADMAP-voice.md) | Research done — Groq covers STT+LLM+TTS free; `allowPaid=false`; failover decided; Persona Lab built | per-tier TTS voices; mic/playback amplitude for the face |

| **Models (routing)** | [`ROADMAP-models.md`](ROADMAP-models.md) | ✅ **BUILT + HW-VERIFIED (all §5.7 boxes CHECKED, 2026-11-29, v1.10.4 build 37)** — `model`/`model echo|atlas|oracle`/`ask` live; keys armed (Groq + OpenRouter); C1 STT failover chain proven on hardware; **full end-to-end voice + LLM verified live: Groq LOW/MEDIUM `HTTP 200` and OpenRouter HARD `HTTP 200`** (the two earlier blockers — TLS `MBEDTLS_ERR_SSL_ALLOC_FAILED` and a `g_chatModel[32]` truncation that clipped the `:free` model name — are fixed in v1.10.3/v1.10.4) | Done — next: the **Avatar** element (hardening **C3** also shipped v1.11.0) |

| **Local AI tier** | [`ROADMAP-pi-local.md`](ROADMAP-pi-local.md) | NOT STARTED — no Raspberry Pi yet | Pi gateway: Piper/Kokoro TTS + whisper STT |



## Active cross-cutting track — platform hardening



> From the 2026-11-29 review of the v1.5.2 PSRAM/heap/Groq-chunking fixes. Memory-safety and test-coverage

> gaps are the priority; `ai_client` failover + `name_extractor` are built+tested but not yet wired into

> the firmware. Itemized action list → [`ROADMAP-hardening.md`](ROADMAP-hardening.md).



| Track | What it covers | Status |

|---|---|---|

| **A — Memory & heap** | buffer-boundary fixes (A1/A2 ✅ v1.5.3), heap-integrity gates at every hand-off (A3 ✅ v1.5.4), leak tripwire, allocator consolidation, low-water telemetry | ACTIVE — A5, A8 next |

| **B — Test coverage** | host-test the chunked de-chunker (B1 ✅ v1.5.4 — 18 tests), **ASan/UBSan gate (B2 ✅ v1.5.4 — 215/215 under clang)**, canary audit, pipeline boundary mocks (**B4 ✅ v1.8.1 — 215/215 with the 2 MB full-cap WAV + per-hop sentinels**), live regression gate | ACTIVE — B3 next |

| **C — Functional wiring** | **C1 ✅ v1.9.0** — `ai_client` failover wired (STT groq→azure→gcp + LLM/TTS classify + `allowPaid=false` gate) · **C2 ✅ v1.10.0** — `name_extractor` spoken-name routing wired (one-shot tier per question, transcript `A: (atlas) …`) · **C3 ✅ v1.11.0** — mid-pipeline failover policy decided + implemented (per-hop failover/abort policy table, `-929` THINK budget guard, session-scoped cooldowns) | **✅ DONE — Track C COMPLETE** · the motivating Groq `HTTP -1` (Models §5.9 #1) now fails over instead of surfacing as `AI error` |

| **D — Docs & housekeeping** | STATUS drift fixed ✅, roadmap links in place, CHANGELOG discipline | DONE / ongoing |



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

| `tools/azure_tts_proxy.py` | tools/ | OpenAI-shaped `/v1/audio/speech` → **Azure Speech SSML** (16 kHz board-ready out); lets the board use Azure neural TTS with no firmware change (`apitts http://<pc>:8001/v1`, `voice emma`) |

| `tools/gcp_tts_proxy.py` | tools/ | same proxy trick for **Google Cloud TTS** (`text:synthesize`, LINEAR16 16 kHz board-ready out; voice aliases + WAV passthrough/wrap); `apitts http://<pc>:8002/v1`, `voice en-US-Neural2-F` (or `neural2f`). Mirror of the Azure proxy |

| `tools/groq_tts_proxy.py` | tools/ | **Groq-Orpheus 2× A/B tool**: OpenAI-shaped `/v1/audio/speech` → live Groq render → **phase-vocoder pitch-preserving time-stretch** (`--speed 2.0` default) → 16 kHz WAV. Answers "is Groq only wrong because it's slow?" (`apitts http://<pc>:8003/v1`, `voice troy`, `ttshint none`). numpy required |

| `tools/tts_blazor/TtsPersonaLab` | tools/tts_blazor/ | TTS Persona Lab — server-side TTS/STT/LLM proxy + A/B + self-tests (Voice element) |



---



## Next actions



0. **Hardening roadmap (priority)** — [`ROADMAP-hardening.md`](ROADMAP-hardening.md): **B1, A3, B2

   (ASan/UBSan gate), B4, C1 (failover wiring, v1.9.0), C2 (spoken-name routing, v1.10.0) and C3

   (mid-pipeline failover policy, v1.11.0) all done — Track C COMPLETE** — **251/251** under native +

   the sanitizer gate. Next: **A5/B5** (leak tripwire + live regression gate), then **B3** (canary audit).

1. **Models hw-verify — ✅ DONE (2026-11-29, v1.10.4 build 37).** §5.7 complete: tier selection +

   C1 failover chain + end-to-end calls all verified live; Groq LOW/MEDIUM and OpenRouter HARD all

   returned `HTTP 200` with real replies. The two blockers found live were firmware bugs now fixed:

   v1.10.3 (LVGL framebuffer → PSRAM; TLS had been `MBEDTLS_ERR_SSL_ALLOC_FAILED` — a board heap-headroom

   shortfall, not ciphers/network, §5.9 #7) and v1.10.4 (`g_chatModel` truncating the OpenRouter `:free`

   model → 400). Next roadmap item: **hardening C3 (mid-pipeline failover policy) — SHIPPED v1.11.0 build 38**.

2. **Avatar (face) - BUILT (v1.27.0 build 64), ONE face = `eyes`, hardware-verify pending.** Full-screen black + the kawaii expressive face: two FLAT solid-cyan glow discs (no pupil/gradient/glint, soft AA glow rim, eyelid blink/THINK-squint/SAD-droop, per-mood squash, breathing bob) + **three new moods** — **HAPPY** "^^" arch eyes + smile + blush ~3.5 s after a reply, **SURPRISED** wide discs + round "o" at LISTEN start, **SLEEPY** heavy droopy lids after ~60 s quiet IDLE — plus **kawaii blush cheeks** and a per-mood mouth (idle smile / parted / "o" / voice-width talk / true frown on SAD). Pure art + pipeline = `src/face_sprite.{h,cpp}` + `tools/gen_face_eyes.py` (ASCII preview of every pose incl. the "^^" arch). (v1.26.0 flat discs, 5 moods — superseded; v1.25.0 glossy — "too polished", superseded; v1.24.0 unanimated discs, superseded.) NEXT: **flash + hardware-verify** `idle/listen/think/speak` + a real reply ending in ~3.5 s of "^^", the surprised "o", the sleepy doze, smile + blush, and the true frown on an AI error ([`ROADMAP-face.md`](ROADMAP-face.md)).

3. **Voice** — per-tier TTS voices (each `ModelEntry` carries its own `tts`/`voice` → wire the registry into the voice element); expose mic/playback amplitude for the face ([`ROADMAP-voice.md`](ROADMAP-voice.md)).

4. **Local AI tier** — once a Raspberry Pi is available ([`ROADMAP-pi-local.md`](ROADMAP-pi-local.md)).



Detailed history → [`CHANGELOG.md`](CHANGELOG.md) · start here → [`README.md`](README.md)

