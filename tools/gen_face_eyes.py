#!/usr/bin/env python3
"""gen_face_eyes.py — preview the EYES sprite-face "art" (v1.25.0).

The EYES face is drawn by the pure `src/face_sprite.cpp` renderer: two
glossy Anki/Vector-style eyes (radial-gradient iris, a defined pupil that
tracks gaze, a white glint, and an eyelid for blink / squint / droop). The
*art* is defined by `FaceSprite::poseFor()` — the mood/blink/gaze/amplitude
-> geometry table. This tool mirrors that exact geometry and renders an
ASCII preview of each pose's sprite frames so the art can be eyeballed
without flashing the board.

Dependency-free: pure Python 3, no PIL. Run:
    python tools/gen_face_eyes.py
"""

# Symmetric mirror of FaceSprite::poseFor() from src/face_sprite.cpp.
def pose_for(mood, open_pct, gaze_dx, gaze_dy, mouth_pct):
    """Return dict of the pose geometry exactly as the firmware would."""
    iris_r = 24.0
    open_pct = max(0, min(100, open_pct))
    squash = 100
    pupil_pct = 38
    gx, gy = gaze_dx, gaze_dy
    if mood == "ALERT":
        squash, pupil_pct, gx, gy = 125, 50, 0, 0
    elif mood == "THINK":
        open_pct = min(open_pct, 62); squash, pupil_pct = 70, 30
    elif mood == "TALK":
        mo = max(0, min(100, mouth_pct)); o = 72 + mo * 28 // 100
        open_pct = min(100, o); squash, pupil_pct = 104, 40
    elif mood == "SAD":
        open_pct = open_pct * 55 // 100; squash, pupil_pct = 70, 34
    else:  # CALM
        squash, pupil_pct = 102, 38
    step = iris_r // 5
    max_off = int(iris_r * 0.55)
    gx = max(-max_off, min(max_off, gx * step))
    gy = max(-max_off, min(max_off, gy * step))
    return dict(iris_r=iris_r, open_pct=open_pct, squash=squash,
                pupil_pct=pupil_pct, gaze_x=gx, gaze_y=gy)


# One eye, ASCII-rendered. '.' bg  '#' pupil  'o' glint  '*' iris.
def render_eye(pose, cx, cy):
    iris_r = int(pose["iris_r"])
    ky = max(3, int(iris_r * pose["squash"] / 100))
    pupil_r = int(iris_r * pose["pupil_pct"] / 100) or 1
    glint_x, glint_y = cx - int(iris_r * 0.34), cy - int(ky * 0.40)
    pdx, pdy = pose["gaze_x"], pose["gaze_y"]
    covered = (100 - pose["open_pct"]) / 100.0
    lid_y = cy - ky + 2 * ky * covered
    rows = []
    for py in range(cy - ky - 1, cy + ky + 2):
        line = []
        for px in range(cx - iris_r - 2, cx + iris_r + 3):
            nx = (px - cx) / iris_r
            ny = (py - cy) / ky
            e = nx * nx + ny * ny
            if e > 1.0:
                line.append(".")
                continue
            if py < lid_y:
                line.append("~")          # eyelid over the top
                continue
            if (px - (cx + pdx)) ** 2 + (py - (cy + pdy)) ** 2 <= pupil_r ** 2:
                line.append("#")          # pupil
            elif (px - glint_x) ** 2 + (py - glint_y) ** 2 <= 2:
                line.append("o")          # glint
            else:
                line.append("*")          # iris gradient
        rows.append("".join(line))
    return rows


FRAMES = [
    ("ROUND",     "CALM",  100,  0,  0, 0),
    ("BLINK",     "CALM",   12,  0,  0, 0),
    ("WIDE",      "ALERT", 100,  0,  0, 0),
    ("THINK",     "THINK", 100,  2, -2, 0),
    ("TALK_SOFT", "TALK",  100,  0,  1, 15),
    ("TALK_OPEN", "TALK",  100,  0,  1, 95),
    ("SAD",       "SAD",   100,  0,  2, 0),
    ("LOOK_L",    "CALM",  100, -2,  0, 0),
    ("LOOK_R",    "CALM",  100,  2,  0, 0),
]

if __name__ == "__main__":
    print("EYES sprite-face preview (mirrors src/face_sprite.cpp poseFor):")
    print('  "#"=pupil  "o"=glint  "*"=iris  "~"=eyelid  "."=bg\n')
    for name, mood, op, gx, gy, mp in FRAMES:
        pose = pose_for(mood, op, gx, gy, mp)
        eye = render_eye(pose, 30, 24)
        print(f"[{name:10s} mood={mood:<5s} open={pose['open_pct']:>3} "
              f"squash={pose['squash']:>3} pupil={pose['pupil_pct']:>2} "
              f"gaze=({pose['gaze_x']:+},{pose['gaze_y']:+})")
        for row in eye:
            print("   " + row)
        print()