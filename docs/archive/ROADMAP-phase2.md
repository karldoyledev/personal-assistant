# ROADMAP-phase2 — the Phase-2 elements (active roadmap)

> **ARCHIVED 2026-12-12 — reference only, not a plan.** Anything still open below was dropped.
> Active plan → [`../ROADMAP.md`](../ROADMAP.md).

> **Purpose — the active roadmap, named after what Phase 2 actually is: four product elements.** Phase 1
> (learning labs + the MVP build) is **archived** in [`archive/`](README.md) and is no longer the
> working plan. Status of everything here → [`STATUS.md`](../STATUS.md) · history → [`CHANGELOG.md`](../CHANGELOG.md)
> · shared rules/hardware/tooling → [`FOUNDATION.md`](../FOUNDATION.md).

---

## The elements

| Element | Roadmap | What it is | State (2026-11-28) |
|---|---|---|---|
| **Avatar (face)** | [`ROADMAP-face.md`](ROADMAP-face.md) | Procedural LVGL face driven by the state machine + audio amplitude | ✅ **DONE** — hardware-verified 2026-12-12 (v1.41.2) |
| **Voice** | [`ROADMAP-voice.md`](ROADMAP-voice.md) | The STT → LLM → TTS pipeline, per-tier voices, the Persona Lab | Research done — Groq free & primary, `allowPaid=false`, failover decided |
| **Models (routing)** | [`ROADMAP-models.md`](ROADMAP-models.md) | Named `low/medium/hard` tiers → provider+model table (`model_registry`, `name_extractor`, `ai_client`) | ✅ **DONE** — hardware-verified 2026-11-29 (v1.10.4) |
| **Local AI tier** | [`ROADMAP-pi-local.md`](ROADMAP-pi-local.md) | Self-hosted TTS + STT on a Raspberry Pi over LAN (offline, unlimited) | NOT STARTED — no Pi available yet |

## How the elements fit together

```mermaid
flowchart LR
    R["Models (routing)"] --> V["Voice (STT → LLM → TTS)"]
    V --> R
    V --> A["Avatar (face)"]
    R -->|"per-tier accent"| A
    V -. "failover tier" .-> P["Local AI tier (Pi)"]
```

- **Models** pick the provider/model per question (spoken name → tier) and hand it to **Voice**.
- **Voice** runs the pipeline and feeds the reply + playback amplitude to the **Avatar**.
- **Local AI tier** slots into Voice's failover chain as the offline, unlimited tier.
- **Cross-cutting hardening** (memory-safety + test gaps from the 2026-11-29 review) applies to every element →
  [`ROADMAP-hardening.md`](ROADMAP-hardening.md).

## Conventions

- Pure modules (`face`, `model_registry`, `name_extractor`, `ai_client`) follow dev rule §1.6 →
  host-tested with `pio test -e native` (Unity); `main.cpp` stays thin glue.
- Diagrams are Mermaid; keys live in `SECRETS.md` — **never** commit them.
