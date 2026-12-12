# ESP32-Display — documentation index

> A voice assistant built on the Freenove ESP32-S3 WROOM (2.8" ILI9341, no touch) with PlatformIO + Arduino.
> The active plan is [`ROADMAP.md`](ROADMAP.md); finished work and older plans are in [`archive/`](archive/README.md).

## Reading order

1. **[STATUS.md](STATUS.md)** — *where we are right now* (single source of truth).
2. **[ROADMAP.md](ROADMAP.md)** — *what we build next*, the only active plan.
3. **[FOUNDATION.md](FOUNDATION.md)** — shared project context, rules, hardware & tooling.
4. **[CHANGELOG.md](CHANGELOG.md)** — the chronological decision & action log (history).
5. **[archive/](archive/README.md)** — finished and dropped plans, reference only.
6. **[STT-TTS-PIPELINE.md](STT-TTS-PIPELINE.md)** — architecture & wire-format for the STT→LLM→TTS hops (chunked-TE, multipart, WAV quirks, failure diagnostics).

## Doc map

| Area | Files | Kind |
|---|---|---|
| **Where we are** | `STATUS.md` | current state (keep current) |
| **Plan** | `ROADMAP.md` | open work only |
| **Foundation** | `FOUNDATION.md` | shared project context / rules / hardware / tooling |
| **AI research** | `archive/ROADMAP-voice.md` §3/§4 + `LLM-openrouter-rotation.md` | provider matrix, failover, model rotation |
| **Architecture (STT/TTS)** | `STT-TTS-PIPELINE.md` | STT→LLM→TTS pipeline wire-format — chunked-TE handling, multipart body, WAV quirks, failure diagnostics |
| **History** | `CHANGELOG.md` | chronological log (newest first) |
| **Archive** | `archive/` | Phase 1 (labs + MVP) and the Phase 2 + hardening roadmaps — reference only |

### Key conventions
- **Pure modules** live in
  `src/` and are host-tested (`pio test -e native`, Unity, dev rule §1.6); `main.cpp` stays thin glue.
- **Diagrams:** Mermaid (`flowchart` / `sequenceDiagram` / `stateDiagram`).
- **Secrets:** API keys live in git-ignored [`SECRETS.md`](../SECRETS.md) — **never** commit keys. ⚠️ `AI_API_NOTES.md` has a real key in it; treat as local scratch and rotate the key.

## Quick state (pointer — the live numbers live in [STATUS.md](STATUS.md))
- Face, voice and model routing are built and run on the board. Versions, tests and build numbers: STATUS.md.
