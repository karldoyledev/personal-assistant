#pragma once
// =====================================================================
//  FIRMWARE VERSION - single source of truth (FOUNDATION dev rule §4)
//
//  The SEMANTIC part (MAJOR.MINOR.PATCH) is hand-edited here. The
//  per-build BUILD NUMBER / timestamp is AUTO-GENERATED at compile time
//  by tools/version_gate.py into src/version_build.h (git-ignored), so
//  every compiled firmware is uniquely identifiable on the board, in the
//  serial log, and via build_info/last_build.txt.
//
//  Bump rules (see docs/FOUNDATION.md "Development rules" §4):
//    - PATCH : bug fix / behaviour correction, no API or visible change.
//    - MINOR : new feature or user-visible behaviour change.
//    - MAJOR : breaking change / new stage.
//  Never ship a build whose sources changed but whose version did NOT.
// =====================================================================
#define FW_NAME            "ESP32-Display assistant"
#define FW_VERSION_MAJOR   1
#define FW_VERSION_MINOR   36
#define FW_VERSION_PATCH   0
// Who produced the C/C++ source of this build (manual builds are rare).
#define FW_AUTHOR          "AI-authored (Claude build)"

// --- build-macro defaults; the REAL values come from version_build.h ----
#ifndef FW_VERSION_BUILD
#define FW_VERSION_BUILD   0
#endif
#ifndef FW_VERSION_TIME
#define FW_VERSION_TIME    "build-info missing"
#endif