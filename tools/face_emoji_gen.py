#!/usr/bin/env python3
"""Generate src/face_emoji_art.h — the EMOJI face-skin sprites (v1.16.0).

Downloads 6 Twemoji faces (Twitter/X emoji art, CC-BY 4.0 — attribution is
kept in docs/STATUS.md and the generated header), upscales each 72px PNG to
96px, and writes them as RGB565 (16bpp, little-endian — the ESP32-S3 native
lv_color_t layout) LVGL image descriptors ready for `lv_img`.

Usage:
    pip install pillow
    python tools/face_emoji_gen.py

Writes src/face_emoji_art.h (sets FACE_EMOJI_READY 1). Re-run any time; the
file is regenerated, not hand-edited.
"""
import io
import struct
import sys
import urllib.request
from pathlib import Path

from PIL import Image

CDN = "https://cdn.jsdelivr.net/gh/twitter/twemoji@14.0.2/assets/72x72"
W, H = 96, 96

# skin mood -> twemoji codepoint (picks that read clearly at 96px on a 2.8" TFT)
FRAMES = [
    ("kEmojiIdle",   "1f642"),  # 🙂 neutral / calm
    ("kEmojiListen", "1f62e"),  # 😮 listening (mouth open)
    ("kEmojiThink",  "1f914"),  # 🤔 thinking
    ("kEmojiTalkA",  "1f604"),  # 😄 speaking (jaw up)
    ("kEmojiTalkB",  "1f606"),  # 😆 speaking (jaw down)
    ("kEmojiSad",    "1f622"),  # 😢 error / sad
]

HEADER_TOP = """\
#pragma once
// =====================================================================
//  face_emoji_art.h — the EMOJI face skin's sprite frames (v1.16.0).
//
//  GENERATED FILE — do NOT hand-edit. Produced by tools/face_emoji_gen.py.
//
//  Art: Twemoji (https://github.com/twitter/twemoji), CC-BY 4.0
//  (https://creativecommons.org/licenses/by/4.0/) — attribution kept in
//  docs/STATUS.md. Pasted into RGB565 (little-endian LVGL lv_color_t order)
//  at %(w)dx%(h)d for `lv_img` (zoom 200 -> 192px on the 2.8" ILI9341).
// =====================================================================
#define FACE_EMOJI_READY 1

#if FACE_EMOJI_READY
#include "lvgl.h"   // lv_image_dsc_t / LV_IMG_CF_TRUE_COLOR
"""


def rgb565(pix):
    r, g, b, _ = pix
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def fmt_bytes(data: bytes) -> str:
    out = []
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02x}" for b in data[i:i + 16])
        out.append("  " + chunk + ",")
    return "\n".join(out)


def main() -> int:
    out = Path(__file__).resolve().parent.parent / "src" / "face_emoji_art.h"
    lines = [HEADER_TOP % {"w": W, "h": H}]
    total = 0
    for name, cp in FRAMES:
        url = f"{CDN}/{cp}.png"
        print(f"fetching {name} ({cp}) ...")
        with urllib.request.urlopen(url, timeout=30) as r:
            png = r.read()
        img = Image.open(io.BytesIO(png)).convert("RGBA")
        if img.size != (72, 72):
            img = img.resize((W, H), Image.LANCZOS)
        else:
            img = img.resize((W, H), Image.LANCZOS)
        # composite onto black (the screen bg) so TRUE_COLOR has no alpha edge
        bg = Image.new("RGBA", (W, H), (0, 0, 0, 255))
        bg.alpha_composite(img)
        raw = b"".join(
            struct.pack("<H", rgb565(bg.getpixel((x, y))))
            for y in range(H) for x in range(W)
        )
        assert len(raw) == W * H * 2
        total += len(raw)
        data_ident = f"{name}_data"
        lines.append(f"LV_ATTRIBUTE_MEM_ALIGN\nstatic const uint8_t {data_ident}[{len(raw)}] = {{")
        lines.append(fmt_bytes(raw))
        lines.append("};")
        lines.append(
            f"const lv_img_dsc_t {name} = "
            f"{{ {{ LV_IMG_CF_TRUE_COLOR, 0, 0, {W}, {H}}}, {len(raw)}, {data_ident} }};\n"
        )
    lines.append("#endif // FACE_EMOJI_READY\n")
    out.write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote {out} ({total} bytes of RGB565 art, {len(FRAMES)} frames)")
    return 0


if __name__ == "__main__":
    try:
        import PIL  # noqa: F401
    except ImportError:
        print("Pillow is required:  pip install pillow", file=sys.stderr)
        sys.exit(2)
    sys.exit(main())