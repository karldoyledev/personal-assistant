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
| **Phase 2 — the elements (ACTIVE)** | **Models (routing) = BUILT** (host-tested) · **Avatar** planned · **Voice** researched (Groq primary, free) · **Pi local** not started |
| **Hardening — review follow-ups (ACTIVE)** | **A1–A3 + B1 shipped** (v1.5.3: two memory bugs fixed · v1.5.4: host-tested chunked de-chunker + heap-integrity gates) · **B2 ASan/UBSan gate shipped** (dev-tooling, **215/215**) · **C1 failover wired v1.9.0** (STT groq→azure→gcp + LLM/TTS classify, `allowPaid=false` gate) → [`ROADMAP-hardening.md`](ROADMAP-hardening.md) |
| **Phase 1 — labs + MVP (ARCHIVED)** | S0–S6 built (S1–S6 hw-verified; S7 unbuilt) · L1–L9 done → [`archive/README.md`](archive/README.md) |
| **Tests** | `pio test -e native` → **215/215 PASS** (18 host suites) · **ASan+UBSan gate** (`tools\test_native_san.ps1`) → **215/215 PASS** |
| **Build** | `pio run` → **SUCCESS v1.9.0 build 30** (RAM ~63.4%, Flash ~42.0%) |
| **Architecture ref** | [`STT-TTS-PIPELINE.md`](STT-TTS-PIPELINE.md) — STT→LLM→TTS wire-format (chunked-TE, multipart, WAV quirks) |

---

## Phase 2 — element status (the active roadmap)

| Element | Roadmap | State | Next |
|---|---|---|---|
| **Avatar (face)** | [`ROADMAP-face.md`](ROADMAP-face.md) | PLANNED — approach decided (procedural LVGL) | build the pure `face` module + LVGL widget |
| **Voice** | [`ROADMAP-voice.md`](ROADMAP-voice.md) | Research done — Groq covers STT+LLM+TTS free; `allowPaid=false`; failover decided; Persona Lab built | per-tier TTS voices; mic/playback amplitude for the face |
| **Models (routing)** | [`ROADMAP-models.md`](ROADMAP-models.md) | **BUILT** — §5.2 tier table (`echo`/`atlas`/`oracle`) + `model`/`ask` wired; 3 new suites; 132/132 tests | **hw-verify**: flash + keys in `src/secrets.h`; end-to-end Groq + OpenRouter HARD (`ROADMAP-models.md` §5.7) |
| **Local AI tier** | [`ROADMAP-pi-local.md`](ROADMAP-pi-local.md) | NOT STARTED — no Raspberry Pi yet | Pi gateway: Piper/Kokoro TTS + whisper STT |

## Active cross-cutting track — platform hardening

> From the 2026-11-29 review of the v1.5.2 PSRAM/heap/Groq-chunking fixes. Memory-safety and test-coverage
> gaps are the priority; `ai_client` failover + `name_extractor` are built+tested but not yet wired into
> the firmware. Itemized action list → [`ROADMAP-hardening.md`](ROADMAP-hardening.md).

| Track | What it covers | Status |
|---|---|---|
| **A — Memory & heap** | buffer-boundary fixes (A1/A2 ✅ v1.5.3), heap-integrity gates at every hand-off (A3 ✅ v1.5.4), leak tripwire, allocator consolidation, low-water telemetry | ACTIVE — A5, A8 next |
| **B — Test coverage** | host-test the chunked de-chunker (B1 ✅ v1.5.4 — 18 tests), **ASan/UBSan gate (B2 ✅ v1.5.4 — 215/215 under clang)**, canary audit, pipeline boundary mocks (**B4 ✅ v1.8.1 — 215/215 with the 2 MB full-cap WAV + per-hop sentinels**), live regression gate | ACTIVE — B3 next |
| **C — Functional wiring** | **C1 ✅ v1.9.0** — `ai_client` failover wired (STT groq→azure→gcp + LLM/TTS classify + `allowPaid=false` gate) · C2 = wire `name_extractor` spoken-name routing | ACTIVE — **C2 next** — the motivating Groq `HTTP -1` (Models §5.9 #1) now fails over instead of surfacing as `AI error` |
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
| `tools/tts_blazor/TtsPersonaLab` | tools/tts_blazor/ | TTS Persona Lab — server-side TTS/STT/LLM proxy + A/B + self-tests (Voice element) |

---

## Next actions

0. **Hardening roadmap (priority)** — [`ROADMAP-hardening.md`](ROADMAP-hardening.md): **B1, A3, B2
   (ASan/UBSan gate, 215/215), B4 and **C1 (failover wiring, v1.9.0)** all done**. Next: **C2** (wire
   `name_extractor` spoken-name routing), then **A5/B5** (leak tripwire + live regression gate).
1. **Models hw-verify** — flash v1.9.0, fill `src/secrets.h` from `SECRETS.md`, run
   `model` / `model <name>` / `ask`, then end-to-end voice on Groq + OpenRouter HARD ([`ROADMAP-models.md`](ROADMAP-models.md) §5.7).
   ⚠️ **2026-11-29: the first live `chat` hit Groq `HTTP -1` (connection refused) at 19:31 while
   WAN + `ping` were fine.** The durable fix is in: **C1 failover (v1.9.0)** — an STT `-1` now fails
   over to azure/gcp instead of ending the session; `chat` reports the `transport` class.
2. **Avatar (face)** — build the pure `face` module + the LVGL widget ([`ROADMAP-face.md`](ROADMAP-face.md)).
3. **Voice** — per-tier TTS voices (each `ModelEntry` carries its own `tts`/`voice` → wire the registry into the voice element); expose mic/playback amplitude for the face ([`ROADMAP-voice.md`](ROADMAP-voice.md)).
4. **Local AI tier** — once a Raspberry Pi is available ([`ROADMAP-pi-local.md`](ROADMAP-pi-local.md)).

Detailed history → [`CHANGELOG.md`](CHANGELOG.md) · start here → [`README.md`](README.md)
