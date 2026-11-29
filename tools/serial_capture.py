#!/usr/bin/env python3
"""serial_capture.py - scripted ESP32 serial reader/controller for Windows.

Part of ESP32-Display learning track (L1 serial lab).
Opens the ESP32-S3 USB-Serial/JTAG console, reads for a while, optionally
sends a command line, then prints everything captured.

For interactive use the standard is the PlatformIO serial monitor
(dev rule §1.6); this script is the scripted/automated fallback. Only one
process can own the COM port at a time -- don't run it while the monitor is open.

Usage examples:
  python tools/serial_capture.py                          # read 6 s
  python tools/serial_capture.py --port COM5 --read 3 --send info --send-read 2
  python tools/serial_capture.py --port COM5 --send "hello assistant"
  python tools/serial_capture.py --raw                    # print bytes, not text
"""
from __future__ import annotations

import argparse
import re
import sys
import time

import serial
import serial.tools.list_ports


def find_port(prefer_vid: int = 0x303A) -> str:
    """Auto-detect the ESP32-S3 COM port (Espressif USB VID 0x303A)."""
    ports = list(serial.tools.list_ports.comports())
    if prefer_vid:
        match = [p for p in ports if p.vid == prefer_vid]
        if match:
            ports = match
    if not ports:
        sys.exit(f"No COM ports found (ESP32 VID 0x{prefer_vid:04X}). Is the board connected?")
    def com_num(p):
        m = re.search(r"(\d+)$", p.device)
        return int(m.group(1)) if m else 0
    return sorted(ports, key=com_num)[-1].device


def main() -> None:
    ap = argparse.ArgumentParser(description="Read/send over ESP32 serial console.")
    ap.add_argument("--port", default=None, help="e.g. COM5 (default: auto-detect)")
    ap.add_argument("--baud", type=int, default=921600)
    ap.add_argument("--read", type=float, default=6.0, help="seconds to read before sending")
    ap.add_argument("--send", default=None, help="one line to send (newline appended)")
    ap.add_argument("--send-read", type=float, default=3.0, help="seconds to read after sending")
    ap.add_argument("--raw", action="store_true", help="print raw bytes instead of decoded text")
    args = ap.parse_args()

    port = args.port or find_port()
    print(f"[serial_capture] opening {port} @ {args.baud}", file=sys.stderr)
    with serial.Serial(port, args.baud, timeout=0.2) as s:
        s.reset_input_buffer()
        buf = bytearray()

        def drain(seconds: float) -> None:
            end = time.time() + seconds
            while time.time() < end:
                chunk = s.read(4096)
                if chunk:
                    buf.extend(chunk)

        drain(args.read)
        if args.send:
            s.write((args.send + "\n").encode())
            drain(args.send_read)

        out = bytes(buf)
        sys.stdout.write(out.hex() + "\n" if args.raw else out.decode("utf-8", "replace"))


if __name__ == "__main__":
    main()