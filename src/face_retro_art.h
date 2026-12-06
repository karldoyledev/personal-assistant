#pragma once
// =====================================================================
//  face_retro_art.h — the RETRO face skin's sprite frames (v1.18.0).
//
//  Own pixel art (drawn for this project, no external assets / no licence
//  obligations): a blocky-retro robot with two BIG glowing COOL-BLUE eyes —
//  the "EVE" vibe (glowing blue eyes) that the GLOW skin failed to capture,
//  drawn as animated SPRITE frames (like the v1.16 CHIBI) instead of LVGL
//  primitives. Painted x8 onto a 160x160 PSRAM canvas at render time.
//
//  Minimal palette (cool-blue theme only):
//    '.' transparent     '#' head (soft cool grey-white)
//    'B' eye (cool blue) 'C' eye highlight (light blue)   'm' mouth (blue)
//
//  Each row is exactly 20 chars. This file is DATA ONLY; the painter maps
//  roles -> colours in src/main.cpp (glue, dev rule 1.6).
// =====================================================================
static const int kRetroW = 20;
static const int kRetroH = 20;

// IDLE — head + two BIG glowing cool-blue eyes + small blue mouth.
static const char* kRetroIdle[kRetroH] = {
  "....############....",
  "..################..",
  ".##################.",
  "####################",
  "###CCBBBB##BBBBCC###",
  "###CBBBBB##BBBBBC###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "####################",
  "########mmmm########",
  "####################",
  "####################",
  "..################..",
  "...##############...",
  ".......########.....",
  "........####........",
  "....................",
};

// BLINK — eyes closed to a thin blue line (2 tall).
static const char* kRetroBlink[kRetroH] = {
  "....############....",
  "..################..",
  ".##################.",
  "####################",
  "####################",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "####################",
  "####################",
  "####################",
  "####################",
  "####################",
  "########mmmm########",
  "####################",
  "####################",
  "..################..",
  "...##############...",
  ".......########.....",
  "........####........",
  "....................",
};

// LISTEN — eyes grow to 8-tall + blue "ear" dots either side (perking up).
static const char* kRetroListen[kRetroH] = {
  "....############....",
  "..################..",
  ".##################.",
  "####################",
  "###CCBBBB##BBBBCC###",
  "###CBBBBB##BBBBBC###",
  "B##BBBBBB##BBBBBB##B",
  "B##BBBBBB##BBBBBB##B",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "########mmmm########",
  "####################",
  "####################",
  "..################..",
  "...##############...",
  ".......########.....",
  "........####........",
  "....................",
};

// THINK — eyes half-lid (look up); the shared THINK ring sweeps around it.
static const char* kRetroThink[kRetroH] = {
  "....############....",
  "..################..",
  ".##################.",
  "####################",
  "###CCBBBB##BBBBCC###",
  "###CBBBBB##BBBBBC###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "####################",
  "####################",
  "####################",
  "########mmmm########",
  "####################",
  "####################",
  "..################..",
  "...##############...",
  ".......########.....",
  "........####........",
  "....................",
};

// SPEAK small — closed smile (same mouth as IDLE; amp picks it or OPEN).
static const char* kRetroSpeak1[kRetroH] = {
  "....############....",
  "..################..",
  ".##################.",
  "####################",
  "###CCBBBB##BBBBCC###",
  "###CBBBBB##BBBBBC###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "####################",
  "########mmmm########",
  "####################",
  "####################",
  "..################..",
  "...##############...",
  ".......########.....",
  "........####........",
  "....................",
};

// SPEAK open — jaw opens (mouth = 2 rows tall).
static const char* kRetroSpeak2[kRetroH] = {
  "....############....",
  "..################..",
  ".##################.",
  "####################",
  "###CCBBBB##BBBBCC###",
  "###CBBBBB##BBBBBC###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "####################",
  "########mmmm########",
  "########mmmm########",
  "####################",
  "..################..",
  "...##############...",
  ".......########.....",
  "........####........",
  "....................",
};

// SAD — eyes droop low (3 tall) + blue frown mouth.
static const char* kRetroSad[kRetroH] = {
  "....############....",
  "..################..",
  ".##################.",
  "####################",
  "####################",
  "####################",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "###BBBBBB##BBBBBB###",
  "####################",
  "####################",
  "####################",
  "########m..m########",
  "####################",
  "####################",
  "..################..",
  "...##############...",
  ".......########.....",
  "........####........",
  "....................",
};

enum kRetroFrame {
  RETRO_FRAME_IDLE   = 0,
  RETRO_FRAME_BLINK  = 1,
  RETRO_FRAME_LISTEN = 2,
  RETRO_FRAME_THINK  = 3,
  RETRO_FRAME_SPEAK1 = 4,
  RETRO_FRAME_SPEAK2 = 5,
  RETRO_FRAME_SAD    = 6,
};

static const int kRetroFrameCount = 7;
// Array-of-pointers (C++ can't brace-init a 2D array from array vars here);
// kRetroFrames[frame][row] indexes exactly like a 2D grid (see painter).
static const char* const* const kRetroFrames[kRetroFrameCount] = {
  kRetroIdle, kRetroBlink, kRetroListen, kRetroThink,
  kRetroSpeak1, kRetroSpeak2, kRetroSad,
};