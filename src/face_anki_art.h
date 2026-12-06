#pragma once
// =====================================================================
//  face_anki_art.h — the ANKI face skin's sprite frames (v1.19.0).
//
//  Own pixel art (drawn for this project, no external assets / no licence
//  obligations): a blocky Cozmo-style robot face — the "two glowing eyes
//  + smile on a dark faceplate" motif from the docs/face.png reference the
//  user keeps pointing at. The real Anki Cozmo art is proprietary
//  (© ANKI LLC), so this is a GENERIC MOTIF redrawn by us, NOT a copy — same
//  treatment as the v1.17 GLOW that was "recreated, not copied". Like the
//  reference: ASYMMETRIC eyes (SMALL left, BIG right), both glowing cool-blue
//  (the "EVE" vibe the RETRO skin uses). Animated like RETRO (sprite frames,
//  not LVGL primitives).
//
//  Minimal cool-blue palette (same family as the RETRO skin):
//    '.' transparent   'D' faceplate (dark charcoal)
//    'B' eye (cool blue) 'C' eye highlight (light blue)  'm' mouth (blue)
//
//  Each row is exactly 20 chars. This file is DATA ONLY; the painter maps
//  roles -> colours in src/main.cpp (glue, dev rule 1.6).
// =====================================================================
static const int kAnkiW = 20;
static const int kAnkiH = 20;

// IDLE — dark faceplate, SMALL left eye + BIG right eye (Cozmo look), smile.
static const char* kAnkiIdle[kAnkiH] = {
  "....................",
  "...DDDDDDDDDDDDDD...",
  "..DDDDDDDDDDDDDDDD..",
  ".DDDDDDDDDDDDDDDDDD.",
  "DDDDCCBDDDDDCCCCCDDD",
  "DDDDCBBDDDDDCBBBBDDD",
  "DDDDCBBDDDDDCBBBBDDD",
  "DDDDBBBDDDDDBBBBBDDD",
  "DDDDDDDDDDDDBBBBBDDD",
  "DDDDDDDDDDDDBBBBBDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDmmDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  ".DDDDDDDDDDDDDDDDDD.",
  "..DDDDDDDDDDDDDDDD..",
  "...DDDDDDDDDDDDDD...",
  "....DDDDDDDDDDDD....",
  "....................",
};

// BLINK — both eyes close to a thin 2-row blue line.
static const char* kAnkiBlink[kAnkiH] = {
  "....................",
  "...DDDDDDDDDDDDDD...",
  "..DDDDDDDDDDDDDDDD..",
  ".DDDDDDDDDDDDDDDDDD.",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDBBBDDDDDBBBBBDDD",
  "DDDDBBBDDDDDBBBBBDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDmmDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  ".DDDDDDDDDDDDDDDDDD.",
  "..DDDDDDDDDDDDDDDD..",
  "...DDDDDDDDDDDDDD...",
  "....DDDDDDDDDDDD....",
  "....................",
};

// LISTEN — both eyes grow (left 4x5, right 6x7) + a wider smile.
static const char* kAnkiListen[kAnkiH] = {
  "....................",
  "...DDDDDDDDDDDDDD...",
  "..DDDDDDDDDDDDDDDD..",
  ".DDDDDDDDDDDDDDDDDD.",
  "DDDCCCBDDDDCCCCCCDDD",
  "DDDCBBBDDDDCBBBBBDDD",
  "DDDCBBBDDDDCBBBBBDDD",
  "DDDBBBBDDDDBBBBBBDDD",
  "DDDBBBBDDDDBBBBBBDDD",
  "DDDDDDDDDDDBBBBBBDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDmmmmDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  ".DDDDDDDDDDDDDDDDDD.",
  "..DDDDDDDDDDDDDDDD..",
  "...DDDDDDDDDDDDDD...",
  "....DDDDDDDDDDDD....",
  "....................",
};

// THINK — eyes half-lid (only the lower rows show); the shared THINK ring
// sweeps around the face.
static const char* kAnkiThink[kAnkiH] = {
  "....................",
  "...DDDDDDDDDDDDDD...",
  "..DDDDDDDDDDDDDDDD..",
  ".DDDDDDDDDDDDDDDDDD.",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDBBBDDDDDBBBBBDDD",
  "DDDDBBBDDDDDBBBBBDDD",
  "DDDDDDDDDDDDBBBBBDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDmmDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  ".DDDDDDDDDDDDDDDDDD.",
  "..DDDDDDDDDDDDDDDD..",
  "...DDDDDDDDDDDDDD...",
  "....DDDDDDDDDDDD....",
  "....................",
};

// SPEAK small — closed smile (amp < 30 picks this).
static const char* kAnkiSpeak1[kAnkiH] = {
  "....................",
  "...DDDDDDDDDDDDDD...",
  "..DDDDDDDDDDDDDDDD..",
  ".DDDDDDDDDDDDDDDDDD.",
  "DDDDCCBDDDDDCCCCCDDD",
  "DDDDCBBDDDDDCBBBBDDD",
  "DDDDCBBDDDDDCBBBBDDD",
  "DDDDBBBDDDDDBBBBBDDD",
  "DDDDDDDDDDDDBBBBBDDD",
  "DDDDDDDDDDDDBBBBBDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDmmmmDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  ".DDDDDDDDDDDDDDDDDD.",
  "..DDDDDDDDDDDDDDDD..",
  "...DDDDDDDDDDDDDD...",
  "....DDDDDDDDDDDD....",
  "....................",
};

// SPEAK open — jaw opens (mouth = 2 rows tall).
static const char* kAnkiSpeak2[kAnkiH] = {
  "....................",
  "...DDDDDDDDDDDDDD...",
  "..DDDDDDDDDDDDDDDD..",
  ".DDDDDDDDDDDDDDDDDD.",
  "DDDDCCBDDDDDCCCCCDDD",
  "DDDDCBBDDDDDCBBBBDDD",
  "DDDDCBBDDDDDCBBBBDDD",
  "DDDDBBBDDDDDBBBBBDDD",
  "DDDDDDDDDDDDBBBBBDDD",
  "DDDDDDDDDDDDBBBBBDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDmmmmDDDDDDDD",
  "DDDDDDDDmmmmDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  ".DDDDDDDDDDDDDDDDDD.",
  "..DDDDDDDDDDDDDDDD..",
  "...DDDDDDDDDDDDDD...",
  "....DDDDDDDDDDDD....",
  "....................",
};

// SAD — eyes droop low (highlight at the BOTTOM = sagging) + flat mouth.
static const char* kAnkiSad[kAnkiH] = {
  "....................",
  "...DDDDDDDDDDDDDD...",
  "..DDDDDDDDDDDDDDDD..",
  ".DDDDDDDDDDDDDDDDDD.",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDBBBDDDDDBBBBBDDD",
  "DDDDCBBDDDDDCBBBBDDD",
  "DDDDCCBDDDDDCCCCCDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDmmDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  "DDDDDDDDDDDDDDDDDDDD",
  ".DDDDDDDDDDDDDDDDDD.",
  "..DDDDDDDDDDDDDDDD..",
  "...DDDDDDDDDDDDDD...",
  "....DDDDDDDDDDDD....",
  "....................",
};

enum kAnkiFrame {
  ANKI_FRAME_IDLE   = 0,
  ANKI_FRAME_BLINK  = 1,
  ANKI_FRAME_LISTEN = 2,
  ANKI_FRAME_THINK  = 3,
  ANKI_FRAME_SPEAK1 = 4,
  ANKI_FRAME_SPEAK2 = 5,
  ANKI_FRAME_SAD    = 6,
};

static const int kAnkiFrameCount = 7;
// kAnkiFrames[frame][row] indexes exactly like a 2D grid (see painter).
static const char* const* const kAnkiFrames[kAnkiFrameCount] = {
  kAnkiIdle, kAnkiBlink, kAnkiListen, kAnkiThink,
  kAnkiSpeak1, kAnkiSpeak2, kAnkiSad,
};