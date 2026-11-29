#!/usr/bin/env python3
"""serial_relay.py - live SHARED console relay for ESP32-Display.

One process owns the COM port (dev rule §3: one owner at a time) and TEES the
console to BOTH a shared --log file (a human tails it to watch live) AND
stdout (the scripted reader / agent captures it). Commands to send to the
board are read from --cmd (a file), so the operator can drive it (e.g. send
"record") without touching the port. Auto-reconnects when the board resets
and the port drops/re-enumerates.

Usage:
  python tools/serial_relay.py                 # auto-detect ESP32 port, log live.log
  python tools/serial_relay.py --port COM5
  python tools/serial_relay.py --log watch.log --cmd cmd.in

Watch live (in another terminal / VS Code):
  Get-Content -Wait -Tail 40 .\\live.log        # PowerShell tail
  tail -f live.log                             # bash

Send a command: append a line to cmd.in:
  Add-Content .\\cmd.in -Value record
"""
from __future__ import annotations

import argparse
import os
import re
import sys
import time

import serial
import serial.tools.list_ports


def find_port(prefer_vid: int = 0x303A) -> str | None:
    ports = [p for p in serial.tools.list_ports.comports() if p.vid == prefer_vid]
    if not ports:
        return None
    return sorted(ports, key=lambda p: int(re.search(r"(\d+)$", p.device).group(1)))[-1].device


def consume_cmd_file(path: str, pos: int) -> tuple[list[str], int]:
    """Read newly-appended command lines from `path` at offset `pos`, then
    delete the consumed bytes so they can never be replayed on a reconnect or
    restart.

    Why: a stale line left in cmd.in would be re-sent from byte 0 the next time
    the relay (re)connects and cut off an in-flight LLM/TTS step. Consuming the
    file means each line is sent exactly once. An unterminated trailing chunk
    (mid-append) is preserved, not lost.

    Returns (cmds, new_pos). Never raises on missing/unreadable file.
    """
    if not os.path.exists(path):
        return [], pos
    try:
        size = os.path.getsize(path)
    except OSError:
        return [], pos
    if size < pos:                   # file truncated/recreated underneath us
        pos = 0
    if size == pos:                  # nothing new
        return [], pos
    try:
        with open(path, "rb") as f:
            f.seek(pos)
            data = f.read()
    except OSError:
        return [], pos

    # A command is only sent once its whole line is present (ends in "\n").
    # If the tail is still being written, leave it alone this round.
    if not data.endswith(b"\n"):
        return [], pos

    cmds = [ln.decode("utf-8", "replace").strip()
            for ln in data[:-1].split(b"\n") if ln.strip()]
    cmds = [c for c in cmds if c]

    # Consume them: clear the file so a later reconnect/restart starts empty
    # (nothing stale to replay), and reset the read position.
    try:
        with open(path, "wb") as f:
            f.write(b"")
    except OSError:
        pass
    return cmds, 0


def selftest() -> int:
    """Offline sanity checks for consume_cmd_file (no board / no serial needed)."""
    import tempfile

    fails = 0

    def check(label: str, got, want) -> None:
        nonlocal fails
        if got != want:
            fails += 1
            print(f"FAIL {label}: got {got!r}, want {want!r}")

    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, "cmd.in")

        # 1. consume a CRLF-terminated line; file ends up empty.
        open(p, "wb").write(b"record\r\n")
        cmds, pos = consume_cmd_file(p, 0)
        check("consume single", (cmds, pos), (["record"], 0))
        check("file emptied", open(p, "rb").read(), b"")

        # 2. nothing new after empty file.
        check("idle", consume_cmd_file(p, 0), ([], 0))

        # 3. two lines consumed, both removed.
        open(p, "wb").write(b"record\r\nip\r\n")
        check("two lines", consume_cmd_file(p, 0), (["record", "ip"], 0))

        # 4. restart/reconnect sees nothing to replay.
        open(p, "wb").write(b"")
        check("restart empty", consume_cmd_file(p, 0), ([], 0))

        # 5. unterminated trailing partial (mid-append) is left untouched.
        open(p, "wb").write(b"reco")          # operator typing, no newline yet
        cmds, pos = consume_cmd_file(p, 0)
        check("partial ignored", (cmds, pos), ([], 0))
        check("partial on disk", open(p, "rb").read(), b"reco")

        # 6. append completes the line -> one command, file cleared.
        open(p, "ab").write(b"rd\r\n")        # file is now "record\r\n"
        check("partial completed", consume_cmd_file(p, 0), (["record"], 0))
        check("file cleared after", open(p, "rb").read(), b"")

    print("selftest:", "FAIL" if fails else "OK", f"({fails} failure(s))")
    return 1 if fails else 0


def main() -> None:
    ap = argparse.ArgumentParser(description="Live shared serial relay.")
    ap.add_argument("--port", default=None, help="COM port (default: auto-detect ESP32)")
    ap.add_argument("--baud", type=int, default=921600)
    ap.add_argument("--log", default="live.log", help="shared log a human tails")
    ap.add_argument("--cmd", default="cmd.in", help="file: append a line to send it to the board")
    ap.add_argument("--selftest", action="store_true",
                    help="run offline cmd-consumption self-tests and exit")
    args = ap.parse_args()

    if args.selftest:
        sys.exit(selftest())

    log = open(args.log, "a", encoding="utf-8", errors="replace")

    def out(text: str) -> None:
        sys.stdout.write(text)
        sys.stdout.flush()
        log.write(text)
        log.flush()

    cmd_pos = 0

    def read_cmds() -> list[str]:
        """Read+REMOVE newly-appended lines from --cmd (see consume_cmd_file)."""
        nonlocal cmd_pos
        cmds, cmd_pos = consume_cmd_file(args.cmd, cmd_pos)
        return cmds

    while True:
        port = args.port or find_port()
        if port is None:
            out("[relay] no ESP32 port found; retrying in 1 s\n")
            time.sleep(1)
            continue
        try:
            s = serial.Serial(port, args.baud, timeout=0.1)
        except Exception as e:
            out(f"[relay] open {port} failed ({e}); retrying in 1 s\n")
            time.sleep(1)
            continue
        out(f"[relay] connected {port} @ {args.baud}  (log={args.log}, cmd={args.cmd})\n")
        s.reset_input_buffer()
        try:
            while True:
                try:
                    chunk = s.read(4096)
                except Exception:
                    chunk = b""
                if chunk:
                    out(chunk.decode("utf-8", "replace"))
                for cmd in read_cmds():
                    out(f">>> {cmd}\n")
                    s.write((cmd + "\n").encode())
                time.sleep(0.01)
        except serial.SerialException:
            out(f"[relay] {port} disconnected (device reset) - reconnecting\n")
        except KeyboardInterrupt:
            out("[relay] stopped\n")
            break
        finally:
            try:
                s.close()
            except Exception:
                pass
        time.sleep(1)


if __name__ == "__main__":
    main()