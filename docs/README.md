# ESP32-Display — documentation index

> A voice assistant built on the Freenove ESP32-S3 WROOM (2.8" ILI9341, no touch) with PlatformIO + Arduino.
> **We are in Phase 2 — the elements** (avatar · voice · models · local AI tier). Phase 1 (labs + MVP) is archived.

## Reading order

1. **[STATUS.md](STATUS.md)** — *where we are right now* (single source of truth).
2. **[ROADMAP-phase2.md](ROADMAP-phase2.md)** — the **active Phase-2 roadmap** (element overview).
3. **[ROADMAP-face.md](ROADMAP-face.md)** — element **avatar (face)**.
4. **[ROADMAP-voice.md](ROADMAP-voice.md)** — element **voice** (STT→LLM→TTS pipeline, per-tier voices, the Persona Lab).
5. **[ROADMAP-models.md](ROADMAP-models.md)** — element **models (routing)** (named low/medium/hard tiers).
6. **[ROADMAP-pi-local.md](ROADMAP-pi-local.md)** — element **local AI tier** (Raspberry Pi).
7. **[FOUNDATION.md](FOUNDATION.md)** — shared project context, rules, hardware & tooling.
8. **[CHANGELOG.md](CHANGELOG.md)** — the chronological decision & action log (history).
9. **[archive/](archive/README.md)** — Phase 1 (learning labs + MVP build), archived.
10. **[STT-TTS-PIPELINE.md](STT-TTS-PIPELINE.md)** — architecture & wire-format for the STT→LLM→TTS hops (chunked-TE, multipart, WAV quirks, failure diagnostics).

## Doc map

| Area | Files | Kind |
|---|---|---|
| **Where we are** | `STATUS.md` | current state (keep current) |
| **Phase 2 — active** | `ROADMAP-phase2.md` + `ROADMAP-face.md` · `ROADMAP-voice.md` · `ROADMAP-models.md` · `ROADMAP-pi-local.md` | the element roadmaps (named after the elements) |
| **Foundation** | `FOUNDATION.md` | shared project context / rules / hardware / tooling |
| **AI research** | `ROADMAP-voice.md` §3/§4 + `LLM-openrouter-rotation.md` | provider matrix, failover, model rotation |
| **Architecture (STT/TTS)** | `STT-TTS-PIPELINE.md` | STT→LLM→TTS pipeline wire-format — chunked-TE handling, multipart body, WAV quirks, failure diagnostics |
| **History** | `CHANGELOG.md` | chronological log (newest first) |
| **Phase 1 (archived)** | `archive/` | labs (L1–L9) + MVP (S0–S7) — no longer active |

### Key conventions
- **Phase-2 elements:** Avatar (face) · Voice · Models (routing) · Local AI tier. Pure modules live in
  `src/` and are host-tested (`pio test -e native`, Unity, dev rule §1.6); `main.cpp` stays thin glue.
- **Diagrams:** Mermaid (`flowchart` / `sequenceDiagram` / `stateDiagram`).
- **Secrets:** API keys live in git-ignored [`SECRETS.md`](../SECRETS.md) — **never** commit keys. ⚠️ `AI_API_NOTES.md` has a real key in it; treat as local scratch and rotate the key.

## Quick state (pointer — the live numbers live in [STATUS.md](STATUS.md))
- **Phase 2 (active):** Models (routing) ✅ **DONE + HW-verified** (v1.10.4 b37) · Voice A/B concluded
  (Azure → GCP → Groq priority; board on Azure `emma`) · Avatar planned · Pi local not started.
- **Phase 1 (archived):** L1–L9 done; S0–S6 built (S1–S6 hw-verified, S7 unbuilt) → [`archive/`](archive/README.md).
- **Tests/build (as of v1.14.1):** `pio test -e native` → **251/251** · sanitizer gate → **251/251** ·
  `pio run` → SUCCESS v1.14.1 build 46 (RAM ~55.6%, Flash ~42.2%), flashed. Refresh from STATUS.md when stale.
