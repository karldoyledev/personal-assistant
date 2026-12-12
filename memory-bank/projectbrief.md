# Project Brief

> **Purpose:** Foundation document — core requirements, goals, and stack. Rarely changes.
> Canonical detail: [`docs/FOUNDATION.md`](../docs/FOUNDATION.md) ("Project identity") · [`docs/README.md`](../docs/README.md).

## Project
- **Name:** `ESP32-Display` — a **voice assistant** firmware.
- **Stack:** PlatformIO + espressif32 + **Arduino** (C++).
- **Board:** Freenove ESP32-S3 WROOM N8R8 → display module **FNK0104A** (2.8" ILI9341, **no touch**).
- **Memory:** 8 MB Flash / 8 MB PSRAM / 320 KB SRAM.

## Core goal
A self-contained, network-connected voice assistant: **record speech → cloud STT → LLM → TTS → play back**, with a live TFT (LVGL) UI showing state, clock, battery, and a chat transcript.

## Key requirements
- **Feedback loop first:** whole STT→LLM→TTS pipeline runs and is *hardware-verified*, not just mocked.
- **Robust offline/degraded behaviour:** no endpoint/key/network → clean fallbacks, never a freeze/hang.
- **Modular + host-testable:** pure, Arduino-free modules under `src/` with Unity suites in `test/` (`pio test -e native`).
- **Memory-safe:** buffer/writer APIs are exactly-bounded with canary tests; ASan+UBSan gate mandatory for memory-touching changes.
- **Uniquely versioned:** every build tagged `vMAJOR.MINOR.PATCH (build N)`.

## Direction decision (2026-11)
**Path A — build the assistant ourselves** on Arduino/PlatformIO. Xiaozhi-esp32 is kept as reference only.

## Phase structure
- **Active plan:** `docs/ROADMAP.md`.
- **Phase 2 (ARCHIVED 2026-12-12):** Avatar (face) · Voice · Models (routing) built; Local AI tier dropped.
- **Phase 1 (ARCHIVED):** learning labs (L1–L9) + MVP build (S0–S7).