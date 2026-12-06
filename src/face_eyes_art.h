#pragma once
// =====================================================================
//  face_eyes_art.h - the EYES face skin's sprite frames (v1.20.0).
//
//  Own pixel art (drawn for this project, no external assets / no licence
//  obligations): the "FULL ANKI" skin - just two BIG glowing COOL-BLUE eyes
//  on black (Vector-style), with the complete Anki behaviour set encoded as
//  10 animated sprite frames (picked by src/main.cpp's eyesFrameFor):
//    ROUND       calm, centred pupil = "looking at you"
//    BLINK       calm slow blink (heavy half-lid)
//    WIDE        listening/curious: taller + big pupil (arousal)
//    THINK       half-lid squint + pupil up-right
//    TALK_SOFT   speaking, low amplitude
//    TALK_OPEN   speaking, high amplitude (open wider)
//    SAD         droop: eyes sit low + heavy lid, pupil down
//    BLINK_ALERT quick full close while listening
//    LOOK_L / LOOK_R  idle gaze wander (aliveness)
//  Palette roles: '.' transparent  'B' cool-blue eye  'C' light-blue
//  highlight  'D' deeper-blue pupil. Each row is exactly 20 chars; this
//  file is DATA ONLY (the painter maps roles -> colours in src/main.cpp).
// =====================================================================
static const int kEyesW = 20;
static const int kEyesH = 20;

static const char* kEyesROUND[kEyesH] = {
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CBDDDDB....CBDDDDB.",
  ".CBDDDDB....CBDDDDB.",
  ".CBDDDDB....CBDDDDB.",
  ".CBBBBBC....CBBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCCCCCC....CCCCCCC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesBLINK[kEyesH] = {
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCBBBBC....CCBBBBC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesWIDE[kEyesH] = {
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CDDDDDB....CDDDDDB.",
  ".CDDDDDB....CDDDDDB.",
  ".CDDDDDB....CDDDDDB.",
  ".CDDDDDB....CDDDDDB.",
  ".CBBBBBC....CBBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCCCCCC....CCCCCCC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesTHINK[kEyesH] = {
  "....................",
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CBBBDDB....CBBBDDB.",
  ".CBBBDDB....CBBBDDB.",
  ".CCBBBBC....CCBBBBC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesTALK_SOFT[kEyesH] = {
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CBDDDDB....CBDDDDB.",
  ".CBDDDDB....CBDDDDB.",
  ".CBBBBBC....CBBBBBC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCCCCCC....CCCCCCC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesTALK_OPEN[kEyesH] = {
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CBDDDDB....CBDDDDB.",
  ".CBDDDDB....CBDDDDB.",
  ".CBBBBBC....CBBBBBC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCCCCCC....CCCCCCC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesSAD[kEyesH] = {
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CBDDDDB....CBDDDDB.",
  ".CBDDDDB....CBDDDDB.",
  ".CBDDDDB....CBDDDDB.",
  ".CBBBBBC....CBBBBBC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCCCCCC....CCCCCCC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesBLINK_ALERT[kEyesH] = {
  "....................",
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCCCCCC....CCCCCCC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesLOOK_L[kEyesH] = {
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CDDDDBB....CDDDDBB.",
  ".CDDDDBB....CDDDDBB.",
  ".CDDDDBB....CDDDDBB.",
  ".CBBBBBC....CBBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCCCCCC....CCCCCCC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

static const char* kEyesLOOK_R[kEyesH] = {
  "....................",
  "....................",
  "....................",
  ".CCCCCCC....CCCCCCC.",
  ".CCBBBBC....CCBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CBBBDDB....CBBBDDB.",
  ".CBBBDDB....CBBBDDB.",
  ".CBBBDDB....CBBBDDB.",
  ".CBBBBBC....CBBBBBC.",
  ".CBBBBBC....CBBBBBC.",
  ".CCBBBBC....CCBBBBC.",
  ".CCCCCCC....CCCCCCC.",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "....................",
  "...................."
};

enum kEyesFrame {
  EYES_FRAME_ROUND       = 0,
  EYES_FRAME_BLINK       = 1,
  EYES_FRAME_WIDE        = 2,
  EYES_FRAME_THINK       = 3,
  EYES_FRAME_TALK_SOFT   = 4,
  EYES_FRAME_TALK_OPEN   = 5,
  EYES_FRAME_SAD         = 6,
  EYES_FRAME_BLINK_ALERT = 7,
  EYES_FRAME_LOOK_L      = 8,
  EYES_FRAME_LOOK_R      = 9,
};

static const int kEyesFrameCount = 10;
// kEyesFrames[frame][row] indexes exactly like a 2D grid (see painter).
static const char* const* const kEyesFrames[kEyesFrameCount] = {
  kEyesROUND, kEyesBLINK, kEyesWIDE, kEyesTHINK, kEyesTALK_SOFT,
  kEyesTALK_OPEN, kEyesSAD, kEyesBLINK_ALERT, kEyesLOOK_L, kEyesLOOK_R,
};
