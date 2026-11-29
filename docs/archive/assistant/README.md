# Assistant devlog (Track B)

One note per stage. Template:

```markdown
# Sx — <stage name>

## Goal
What does this stage deliver?

## Architecture diagram
```mermaid
flowchart LR
    A[Component A] --> B[Component B]
```

## Sequence diagram (primary flow)
```mermaid
sequenceDiagram
    A->>B: message
    B-->>A: reply
```

## Interface map / state machine
| Signal / bus / state | Value / pin / format | Notes |
|---|---|---|
|  |  |  |

## Design decisions
- choices made and why (points back to ROADMAP open questions where relevant)

## Build evidence
- commands run, output, photos/results on hardware

## Issues & fixes
- what broke and how it was solved

## Next
- link to the next stage
```

Stage index:

- S0 Define MVP + backend — ✅ done ([S0_mvp_backend.md](S0_mvp_backend.md)) 2026-11-23
- S1 Hardware bring-up — ✅ done ([S1_hardware_bringup.md](S1_hardware_bringup.md)) 2026-11-23
- S2 Audio I/O module — ✅ done ([S2_audio_io.md](S2_audio_io.md)) 2026-11-23
- S3 Network module — ✅ done & hardware-verified ([S3_network.md](S3_network.md)) 2026-11-23
- S4 UI shell (LVGL) — ✅ done & hardware-verified ([S4_ui_shell.md](S4_ui_shell.md)) 2026-11-23
- S5 Assistant state machine — ✅ implemented 2026-11-24 ([S5_state_machine.md](S5_state_machine.md)) — 84/84 host tests; on-hardware verify via monitor (pending)
- S6 AI backend integration — ✅ implemented 2026-11-24 ([S6_ai_backend.md](S6_ai_backend.md)) — STT→LLM→TTS pipeline, 98/98 host tests; on-hardware verify via monitor
- S6 AI backend integration — ⬜
- S7 Polish — ⬜