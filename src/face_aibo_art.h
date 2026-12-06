#pragma once
// =====================================================================
//  face_aibo_art.h — the AIBO face skin's sprite frames (v1.19.0).
//
//  Own pixel art (drawn for this project, no external assets / no licence
//  obligations): a RETRO ROBOT-DOG head — a rounded silver-white head, two
//  dark floppy ears, and two BIG close-set COOL-BLUE glowing eyes + a small
//  smile (the 1999 Sony Aibo vibe, redesigned by us as a generic pixel
//  robot pup; nothing copied from Sony's product).
//
//  Minimal cool-blue palette (same family as the RETRO skin):
//    '.' transparent   '#' head (silver-white)
//    'D' ears / dark detail  'B' eye (cool blue)
//    'C' eye highlight (light blue)  'm' mouth (blue)
//
//  Each row is exactly 20 chars. This file is DATA ONLY; the painter maps
//  roles -> colours in src/main.cpp (glue, dev rule 1.6).
// =====================================================================
static const int kAiboW = 20;
static const int kAiboH = 20;

// IDLE — rounded head, dark floppy ears, two big glowing eyes + smile.
static const char* kAiboIdle[kAiboH] = {
  "....................",
  "....................",
  "..################..",
  ".##################.",
  "####################",
  "DD################DD",
  "DD###CCBDDDDCCB###DD",
  "DD###CBBDDDDCBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD################DD",
  "DD###DDDDmmDDDD###DD",
  "DD################DD",
  "DD################DD",
  ".##################.",
  "..################..",
  "...##############...",
  "....................",
  "....................",
};

// BLINK — both eyes close to a thin 1-row lid line.
static const char* kAiboBlink[kAiboH] = {
  "....................",
  "....................",
  "..################..",
  ".##################.",
  "####################",
  "DD################DD",
  "DD################DD",
  "DD###CCBDDDDCCB###DD",
  "DD################DD",
  "DD################DD",
  "DD################DD",
  "DD################DD",
  "DD###DDDDmmDDDD###DD",
  "DD################DD",
  "DD################DD",
  ".##################.",
  "..################..",
  "...##############...",
  "....................",
  "....................",
};

// LISTEN — the big eyes grow to 5x5 + a bright top highlight.
static const char* kAiboListen[kAiboH] = {
  "....................",
  "....................",
  "..################..",
  ".##################.",
  "####################",
  "DD################DD",
  "DD##CCBBBDDCCBBB##DD",
  "DD##CBBBBDDCBBBB##DD",
  "DD##CBBBBDDCBBBB##DD",
  "DD##CBBBBDDCBBBB##DD",
  "DD##CBBBBDDCBBBB##DD",
  "DD################DD",
  "DD###DDDDmmDDDD###DD",
  "DD################DD",
  "DD################DD",
  ".##################.",
  "..################..",
  "...##############...",
  "....................",
  "....................",
};

// THINK — eyes half-lid (only the lower rows); the THINK ring sweeps.
static const char* kAiboThink[kAiboH] = {
  "....................",
  "....................",
  "..################..",
  ".##################.",
  "####################",
  "DD################DD",
  "DD################DD",
  "DD################DD",
  "DD###BBBDDDDBBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD################DD",
  "DD###DDDDmmDDDD###DD",
  "DD################DD",
  "DD################DD",
  ".##################.",
  "..################..",
  "...##############...",
  "....................",
  "....................",
};

// SPEAK small — the smile widens (amp < 30 picks this).
static const char* kAiboSpeak1[kAiboH] = {
  "....................",
  "....................",
  "..################..",
  ".##################.",
  "####################",
  "DD################DD",
  "DD###CCBDDDDCCB###DD",
  "DD###CBBDDDDCBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD################DD",
  "DD###DDDmmmmDDD###DD",
  "DD################DD",
  "DD################DD",
  ".##################.",
  "..################..",
  "...##############...",
  "....................",
  "....................",
};

// SPEAK open — the mouth opens to 2 rows.
static const char* kAiboSpeak2[kAiboH] = {
  "....................",
  "....................",
  "..################..",
  ".##################.",
  "####################",
  "DD################DD",
  "DD###CCBDDDDCCB###DD",
  "DD###CBBDDDDCBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD###BBBDDDDBBB###DD",
  "DD################DD",
  "DD###DDDmmmmDDD###DD",
  "DD###DDDmmmmDDD###DD",
  "DD################DD",
  ".##################.",
  "..################..",
  "...##############...",
  "....................",
  "....................",
};

// SAD — eyes droop low (highlight at the BOTTOM = sagging) + flat mouth.
static const char* kAiboSad[kAiboH] = {
  "....................",
  "....................",
  "..################..",
  ".##################.",
  "####################",
  "DD################DD",
  "DD################DD",
  "DD################DD",
  "DD################DD",
  "DD###BBBDDDDBBB###DD",
  "DD###CCBDDDDCCB###DD",
  "DD################DD",
  "DD###DDDDmmDDDD###DD",
  "DD################DD",
  "DD################DD",
  ".##################.",
  "..################..",
  "...##############...",
  "....................",
  "....................",
};

enum kAiboFrame {
  AIBO_FRAME_IDLE   = 0,
  AIBO_FRAME_BLINK  = 1,
  AIBO_FRAME_LISTEN = 2,
  AIBO_FRAME_THINK  = 3,
  AIBO_FRAME_SPEAK1 = 4,
  AIBO_FRAME_SPEAK2 = 5,
  AIBO_FRAME_SAD    = 6,
};

static const int kAiboFrameCount = 7;
// kAiboFrames[frame][row] indexes exactly like a 2D grid (see painter).
static const char* const* const kAiboFrames[kAiboFrameCount] = {
  kAiboIdle, kAiboBlink, kAiboListen, kAiboThink,
  kAiboSpeak1, kAiboSpeak2, kAiboSad,
};