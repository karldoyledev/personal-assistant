#pragma once
// =====================================================================
//  face_bmo_art.h — the BMO face skin's sprite frames (v1.19.0).
//
//  Own pixel art (drawn for this project, no external assets / no licence
//  obligations): a boxy RETRO GAME-CONSOLE pal — a chunky rounded square
//  body in cool grey-white, an antenna sticking out of the top-right, and a
//  dark screen bezel where two BIG COOL-BLUE glowing eyes + a smile live.
//  The silhouette is the "boxy screen robot" genre (the user picked this
//  one as "BMO-style"); nothing is copied from the Adventure Time show.
//
//  Minimal cool-blue palette (same family as the RETRO skin):
//    '.' transparent   '#' body (cool grey-white)
//    'D' screen bezel (dark)  'B' eye (cool blue)
//    'C' eye highlight (light blue)  'm' mouth (blue)
//
//  Each row is exactly 20 chars. This file is DATA ONLY; the painter maps
//  roles -> colours in src/main.cpp (glue, dev rule 1.6).
// =====================================================================
static const int kBmoW = 20;
static const int kBmoH = 20;

// IDLE — antenna + square body + screen with two big eyes + smile.
static const char* kBmoIdle[kBmoH] = {
  "....................",
  "................BB..",
  "................##..",
  ".##################.",
  "####################",
  "####################",
  "####################",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDCCBBDDDDCCBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDDDDDDmmDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "####################",
  "####################",
  "####################",
  ".##################.",
  "....................",
};

// BLINK — the screen eyes close to a 1-row lid line.
static const char* kBmoBlink[kBmoH] = {
  "....................",
  "................BB..",
  "................##..",
  ".##################.",
  "####################",
  "####################",
  "####################",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDCCBBDDDDCCBBDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDmmDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "####################",
  "####################",
  "####################",
  ".##################.",
  "....................",
};

// LISTEN — antenna tip brightens + the screen eyes grow to 5x4.
static const char* kBmoListen[kBmoH] = {
  "....................",
  "................CC..",
  "................##..",
  ".##################.",
  "####################",
  "####################",
  "####################",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DCCCBBDDDDCCCBBD##",
  "##DCCBBBDDDDCCBBBD##",
  "##DCCBBBDDDDCCBBBD##",
  "##DCCBBBDDDDCCBBBD##",
  "##DDDDDDDmmDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "####################",
  "####################",
  "####################",
  ".##################.",
  "....................",
};

// THINK — the screen eyes half-lid (only the lower rows); THINK ring sweeps.
static const char* kBmoThink[kBmoH] = {
  "....................",
  "................BB..",
  "................##..",
  ".##################.",
  "####################",
  "####################",
  "####################",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDDDDDDmmDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "####################",
  "####################",
  "####################",
  ".##################.",
  "....................",
};

// SPEAK small — the screen smile widens (amp < 30 picks this).
static const char* kBmoSpeak1[kBmoH] = {
  "....................",
  "................BB..",
  "................##..",
  ".##################.",
  "####################",
  "####################",
  "####################",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDCCBBDDDDCCBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDDDDDmmmmDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "####################",
  "####################",
  "####################",
  ".##################.",
  "....................",
};

// SPEAK open — the screen mouth opens to 2 rows.
static const char* kBmoSpeak2[kBmoH] = {
  "....................",
  "................BB..",
  "................##..",
  ".##################.",
  "####################",
  "####################",
  "####################",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDCCBBDDDDCCBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDDDDDmmmmDDDDDD##",
  "##DDDDDDmmmmDDDDDD##",
  "####################",
  "####################",
  "####################",
  ".##################.",
  "....................",
};

// SAD — the screen eyes droop (shift down) + a pressed mouth.
static const char* kBmoSad[kBmoH] = {
  "....................",
  "................BB..",
  "................##..",
  ".##################.",
  "####################",
  "####################",
  "####################",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDCBBBDDDDCBBBDD##",
  "##DDDDDDDmmDDDDDDD##",
  "##DDDDDDDDDDDDDDDD##",
  "####################",
  "####################",
  "####################",
  ".##################.",
  "....................",
};

enum kBmoFrame {
  BMO_FRAME_IDLE   = 0,
  BMO_FRAME_BLINK  = 1,
  BMO_FRAME_LISTEN = 2,
  BMO_FRAME_THINK  = 3,
  BMO_FRAME_SPEAK1 = 4,
  BMO_FRAME_SPEAK2 = 5,
  BMO_FRAME_SAD    = 6,
};

static const int kBmoFrameCount = 7;
// kBmoFrames[frame][row] indexes exactly like a 2D grid (see painter).
static const char* const* const kBmoFrames[kBmoFrameCount] = {
  kBmoIdle, kBmoBlink, kBmoListen, kBmoThink,
  kBmoSpeak1, kBmoSpeak2, kBmoSad,
};