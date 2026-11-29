# Product Context — why this project exists

> **Purpose:** why the project exists, the problems it solves, UX goals.
> Canonical decision record: [`docs/archive/assistant/S0_mvp_backend.md`](../docs/archive/assistant/S0_mvp_backend.md).

## Why it exists
Explore and build a real, physically-present voice assistant on ESP32 hardware — moving from learning labs to a usable MVP, then a set of "elements" (avatar face, voice, model routing, local AI tier).

## Problem it solves
Create an assistant that works like a consumer assistant (record → think → speak) while being **fully inspectable and modifiable**: open firmware, no opaque cloud box, unit-testable core logic.

## UX goals
- Tap-hold **BOOT** = push-to-talk (PTT): LISTEN → THINK → SPEAK → IDLE.
- Live on-screen status: state, clock/date, battery, network, and a scrollable chat transcript (U:/A: lines).
- Always-usable even when the AI is unreachable (graceful offline echo/fallback).

## Key UX/build decisions (2026-11)
- Voice interaction = **record-send-play** + cloud AI (OpenAI-compatible STT→LLM→TTS). Streaming deferred; transport kept swappable.
- **USB power only** — battery stays a display feature.
- No touch screen → a physical button is the input device, and LVGL scroll is driven by tap.