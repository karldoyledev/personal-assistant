#!/usr/bin/env python3
"""Generate src/face_eyes_art.h - the "full Anki" eyes skin (v1.20.0).

Two big cool-blue glowing eyes on black (Vector-style), 20x20 sprite frames.
Behaviour is chosen by src/main.cpp's eyesFrameFor(); this file is DATA ONLY.

Palette roles (mapped to colours in src/main.cpp):
  '.' transparent   'B' cool-blue eye   'C' light-blue highlight
  'D' deeper-blue pupil
"""
import os

# Each eye is 7 columns wide: cols 1-7 (left eye) and 12-18 (right eye),
# gap cols 8-11, margins col 0 and col 19. Both eyes share one row spec.
SPECS = {
    "TOP":        "CCCCCCC",  # top edge (bright)
    "N1":         "CCBBBBC",  # just below top
    "BODY":       "CBBBBBC",  # body
    "PUPIL_C":    "CBDDDDB",  # centred pupil
    "PUPIL_BIG":  "CDDDDDB",  # big pupil (curious/listening)
    "PUPIL_L":    "CDDDDBB",  # pupil left (wander)
    "PUPIL_R":    "CBBBDDB",  # pupil right (wander / look-up-right)
}
for _v in SPECS.values():
    assert len(_v) == 7, _v


def blank():
    return ["." * 20 for _ in range(20)]


def eye_row(spec):
    # margin(1) + eyeL(7) + gap(4) + eyeR(7) + margin(1) = 20
    s = SPECS[spec]
    row = "." + s + "...." + s + "."
    assert len(row) == 20, row
    return row


def set_rows(frame, rows):
    for r, spec in rows.items():
        frame[r] = eye_row(spec)


def make(rows):
    fr = blank()
    set_rows(fr, rows)
    return fr


FRAMES = {
    # ROUND - calm, centred pupil = "looking at you"
    "ROUND": make({3: "TOP", 4: "N1", 5: "BODY", 6: "PUPIL_C", 7: "PUPIL_C",
                   8: "PUPIL_C", 9: "BODY", 10: "BODY", 11: "N1", 12: "TOP"}),
    # BLINK - calm slow blink (heavy half-lid close)
    "BLINK": make({3: "TOP", 4: "N1", 5: "N1"}),
    # WIDE - listening/curious: taller + big pupil (arousal cue)
    "WIDE": make({2: "TOP", 3: "N1", 4: "BODY", 5: "BODY", 6: "BODY",
                  7: "PUPIL_BIG", 8: "PUPIL_BIG", 9: "PUPIL_BIG",
                  10: "PUPIL_BIG", 11: "BODY", 12: "BODY", 13: "N1",
                  14: "TOP"}),
    # THINK - half-lid squint + pupil up-right
    "THINK": make({4: "TOP", 5: "N1", 6: "PUPIL_R", 7: "PUPIL_R", 8: "N1"}),
    # TALK_SOFT - speaking, low amplitude
    "TALK_SOFT": make({3: "TOP", 4: "N1", 5: "BODY", 6: "PUPIL_C",
                       7: "PUPIL_C", 8: "BODY", 9: "N1", 10: "TOP"}),
    # TALK_OPEN - speaking, high amplitude (eyes open wider)
    "TALK_OPEN": make({3: "TOP", 4: "N1", 5: "BODY", 6: "BODY",
                       7: "PUPIL_C", 8: "PUPIL_C", 9: "BODY", 10: "N1",
                       11: "TOP"}),
    # SAD - droop: eyes sit low, heavy lid on top, pupil down
    "SAD": make({7: "TOP", 8: "N1", 9: "PUPIL_C", 10: "PUPIL_C",
                 11: "PUPIL_C", 12: "BODY", 13: "N1", 14: "TOP"}),
    # BLINK_ALERT - quick full close while listening
    "BLINK_ALERT": make({4: "TOP", 5: "N1", 6: "TOP"}),
    # LOOK_L - idle gaze wanders left
    "LOOK_L": make({3: "TOP", 4: "N1", 5: "BODY", 6: "PUPIL_L", 7: "PUPIL_L",
                    8: "PUPIL_L", 9: "BODY", 10: "BODY", 11: "N1", 12: "TOP"}),
    # LOOK_R - idle gaze wanders right
    "LOOK_R": make({3: "TOP", 4: "N1", 5: "BODY", 6: "PUPIL_R", 7: "PUPIL_R",
                    8: "PUPIL_R", 9: "BODY", 10: "BODY", 11: "N1", 12: "TOP"}),
}

ORDER = ["ROUND", "BLINK", "WIDE", "THINK", "TALK_SOFT", "TALK_OPEN",
         "SAD", "BLINK_ALERT", "LOOK_L", "LOOK_R"]

# Validate every frame: 20 rows x 20 chars, only allowed role chars.
for _name, _fr in FRAMES.items():
    assert len(_fr) == 20, _name
    for _row in _fr:
        assert len(_row) == 20, (_name, _row)
        for _c in _row:
            assert _c in (".", "#", "D", "B", "C", "m"), (_name, _row)

HDR = """#pragma once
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

"""

BLOCK = """static const char* kEyes{name}[kEyesH] = {{
{rows}
}};

"""

def lines(name, frame):
    body = ",\n".join('  "{r}"'.format(r=row) for row in frame)
    return BLOCK.format(name=name, rows=body)

out = [HDR]
for name in ORDER:
    out.append(lines(name, FRAMES[name]))

out.append("""enum kEyesFrame {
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
""")

path = os.path.join(os.path.dirname(__file__), "..", "src", "face_eyes_art.h")
path = os.path.normpath(path)
with open(path, "w", newline="\n", encoding="utf-8") as f:
    f.write("".join(out))
print("wrote", path, "frames:", len(ORDER))