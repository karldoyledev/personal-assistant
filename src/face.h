#pragma once
#include <cstdint>
#include "state_machine.h"   // AssistantState (pure, host-testable)

// The assistant's face (ROADMAP-face.md — the "Avatar" Phase-2 element).
//
// This is the PURE, Arduino-free, host-testable analog of the face: it turns the
// assistant state + a wall clock + a (playback) amplitude into the small set of
// numbers the procedural LVGL widget renders. The LVGL rendering itself stays in
// src/main.cpp (thin glue, dev rule §1.6) — this module only owns the *logic* of
// "what should the face look like right now", so it can be unit-tested on a PC.
//
//   blink     : periodic eye closure (works in every state — faces blink)
//   breath    : a gentle body/head swell so IDLE still feels alive
//   mouth     : opens with playback amplitude while SPEAK; small otherwise
//   think     : a 0..100 sweep that drives the THINK spinner/dots
//   listening : LISTEN shows "ears"/a highlight ring
//   accent    : per-tier colour (LOW green / MEDIUM blue / HARD amber) — the
//               LVGL glue overrides this with the tier actually in play.

// The blink rhythm — exposed so host tests can target a known phase.
namespace Face {
  const uint32_t kBlinkPeriodMs = 2800u;   // ms between blinks
  const uint32_t kBlinkClosedMs = 180u;    // ms each blink takes (close+open)
}

struct FaceColor {
  uint8_t r, g, b;
};

struct FaceParams {
  int       eyeOpenPct;    // 0..100  — blink curve (100 = wide open)
  int       mouthOpenPct;  // 0..100  — SPEAK: follows playback amplitude
  int       thinkPct;      // 0..100  — THINK: animated sweep (drives spinner)
  bool      listening;     // LISTEN: highlight ears / ring
  FaceColor accent;        // per-tier accent (default LOW green; glue overrides)
  int       breathePct;    // 0..100  — idle breathing swell (~20..32)
};

// Per-tier accent colour (ROADMAP-face.md "Per-tier accent colour"):
//   0 = LOW green · 1 = MEDIUM blue · 2 = HARD amber. Anything else -> LOW
// (defensive — invalid tier never yields an invalid colour).
FaceColor faceAccentForTier(int tierIndex);

// Blend accent `a` toward `b` by blend (0..100, clamped). The LVGL glue uses it
// for a smooth colour transition when the tier changes mid-session.
FaceColor faceAccentBlend(FaceColor a, FaceColor b, uint8_t blend);

// The authoritative "what should the face look like right now". Deterministic
// for fixed inputs, so it is trivially host-testable and predictable.
//   nowMs   — wall clock (drives blink / think sweep / breathing)
//   sinceMs — ms since the current assistant state began
//   ampPct  — 0..100 playback amplitude while speaking, else ~0
FaceParams faceParamsFor(AssistantState s, uint32_t nowMs, uint32_t sinceMs, int ampPct);