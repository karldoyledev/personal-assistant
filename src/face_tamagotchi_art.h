#pragma once
// =====================================================================
//  face_tamagotchi_art.h — the TAMAGOTCHI face skin's sprite frames (v1.19.0).
//
//  Own pixel art (drawn for this project, no external assets / no licence
//  obligations): a classic 90s DIGITAL-PET look — a rounded egg-shell body
//  in cool grey-white, a little antenna, and a dark LCD screen band where
//  the big COOL-BLUE pixel eyes + mouth live. Inspired by the retro
//  keychain-pocket style, NOT a copy of Bandai's Tamagotchi device/IP.
//
//  Minimal cool-blue palette (same family as the RETRO skin):
//    '.' transparent   '#' shell (cool grey-white)
//    'D' LCD screen (dark)  'B' eye (cool blue)
//    'C' eye highlight (light blue)  'm' mouth (blue)
//
//  Each row is exactly 20 chars. This file is DATA ONLY; the painter maps
//  roles -> colours in src/main.cpp (glue, dev rule 1.6).
// =====================================================================
static const int kTamagotchiW = 20;
static const int kTamagotchiH = 20;

// IDLE — egg body + antenna + screen with two pixel eyes + smile.
static const char* kTamagotchiIdle[kTamagotchiH] = {
  "....................",
  ".........##.........",
  ".........##.........",
  ".....##########.....",
  "....############....",
  "...##############...",
  "..################..",
  "..####DDDDDDDD####..",
  ".####DDDDDDDDDD####.",
  ".####DCCBDDCCBD####.",
  ".####DBBBDDBBBD####.",
  ".####DDDDmmDDDD####.",
  ".####DDDDDDDDDD####.",
  "..####DDDDDDDD####..",
  "..################..",
  "...##############...",
  "....############....",
  ".....##########.....",
  ".......######.......",
  "....................",
};

// BLINK — the screen eyes close to a thin 1-row blue line.
static const char* kTamagotchiBlink[kTamagotchiH] = {
  "....................",
  ".........##.........",
  ".........##.........",
  ".....##########.....",
  "....############....",
  "...##############...",
  "..################..",
  "..####DDDDDDDD####..",
  ".####DDDDDDDDDD####.",
  ".####DDDDDDDDDD####.",
  ".####DBBBDDBBBD####.",
  ".####DDDDDDDDDD####.",
  ".####DDDDmmDDDD####.",
  "..####DDDDDDDD####..",
  "..################..",
  "...##############...",
  "....############....",
  ".....##########.....",
  ".......######.......",
  "....................",
};

// LISTEN — antenna tip glows bright + the screen eyes grow to 4x3.
static const char* kTamagotchiListen[kTamagotchiH] = {
  "....................",
  ".........BBB........",
  ".........##.........",
  ".....##########.....",
  "....############....",
  "...##############...",
  "..################..",
  "..####DDDDDDDD####..",
  ".####DDDDDDDDDD####.",
  ".####CCBBDDCCBB####.",
  ".####CBBBDDCBBB####.",
  ".####CBBBDDCBBB####.",
  ".####DDDDmmDDDD####.",
  ".####DDDDDDDDDD####.",
  "..################..",
  "...##############...",
  "....############....",
  ".....##########.....",
  ".......######.......",
  "....................",
};

// THINK — screen eyes squint to a half-lid line; the THINK ring sweeps.
static const char* kTamagotchiThink[kTamagotchiH] = {
  "....................",
  ".........##.........",
  ".........##.........",
  ".....##########.....",
  "....############....",
  "...##############...",
  "..################..",
  "..####DDDDDDDD####..",
  ".####DDDDDDDDDD####.",
  ".####DDDDDDDDDD####.",
  ".####DCCBDDCCBD####.",
  ".####DDDDDDDDDD####.",
  ".####DDDDmmDDDD####.",
  "..####DDDDDDDD####..",
  "..################..",
  "...##############...",
  "....############....",
  ".....##########.....",
  ".......######.......",
  "....................",
};

// SPEAK small — the screen smile widens (amp < 30 picks this).
static const char* kTamagotchiSpeak1[kTamagotchiH] = {
  "....................",
  ".........##.........",
  ".........##.........",
  ".....##########.....",
  "....############....",
  "...##############...",
  "..################..",
  "..####DDDDDDDD####..",
  ".####DDDDDDDDDD####.",
  ".####DCCBDDCCBD####.",
  ".####DBBBDDBBBD####.",
  ".####DDDmmmmDDD####.",
  ".####DDDDDDDDDD####.",
  "..####DDDDDDDD####..",
  "..################..",
  "...##############...",
  "....############....",
  ".....##########.....",
  ".......######.......",
  "....................",
};

// SPEAK open — the screen mouth opens to 2 rows.
static const char* kTamagotchiSpeak2[kTamagotchiH] = {
  "....................",
  ".........##.........",
  ".........##.........",
  ".....##########.....",
  "....############....",
  "...##############...",
  "..################..",
  "..####DDDDDDDD####..",
  ".####DDDDDDDDDD####.",
  ".####DCCBDDCCBD####.",
  ".####DBBBDDBBBD####.",
  ".####DDDmmmmDDD####.",
  ".####DDDmmmmDDD####.",
  "..####DDDDDDDD####..",
  "..################..",
  "...##############...",
  "....############....",
  ".....##########.....",
  ".......######.......",
  "....................",
};

// SAD — furrowed brow + eyes drooped low, mouth gone.
static const char* kTamagotchiSad[kTamagotchiH] = {
  "....................",
  ".........##.........",
  ".........##.........",
  ".....##########.....",
  "....############....",
  "...##############...",
  "..################..",
  "..####DDDDDDDD####..",
  ".####DDDDDDDDDD####.",
  ".####DDDDDDDDDD####.",
  ".####DDDDmmDDDD####.",
  ".####DCCBDDCCBD####.",
  ".####DBBBDDBBBD####.",
  ".####DDDDDDDDDD####.",
  "..################..",
  "...##############...",
  "....############....",
  ".....##########.....",
  ".......######.......",
  "....................",
};

enum kTamagotchiFrame {
  TAMAGOTCHI_FRAME_IDLE   = 0,
  TAMAGOTCHI_FRAME_BLINK  = 1,
  TAMAGOTCHI_FRAME_LISTEN = 2,
  TAMAGOTCHI_FRAME_THINK  = 3,
  TAMAGOTCHI_FRAME_SPEAK1 = 4,
  TAMAGOTCHI_FRAME_SPEAK2 = 5,
  TAMAGOTCHI_FRAME_SAD    = 6,
};

static const int kTamagotchiFrameCount = 7;
// kTamagotchiFrames[frame][row] indexes exactly like a 2D grid (see painter).
static const char* const* const kTamagotchiFrames[kTamagotchiFrameCount] = {
  kTamagotchiIdle, kTamagotchiBlink, kTamagotchiListen, kTamagotchiThink,
  kTamagotchiSpeak1, kTamagotchiSpeak2, kTamagotchiSad,
};