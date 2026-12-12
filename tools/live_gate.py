#!/usr/bin/env python3
"""live_gate.py - live leak + regression gate on the real board (hardening A5 + B5).

Runs full voice cycles and fails if the board leaks memory, freezes, reboots,
corrupts its heap or rejects a WAV. One cycle is:
  record  -> STT -> LLM -> TTS -> playback
  say ... -> a two-part spoken answer (each part is allocated separately)

Leak check: cycle 1 is a warm-up (buffers that are allocated once and kept, such
as the long-answer text). The baseline is taken after it, then compared with the
reading after each later cycle.
  - Free PSRAM is corrected for the last WAV, which the firmware keeps for `play`
    and whose size differs with every reply. `audio` reports that size.
  - `Min heap` / `Min PSRAM` are shown but never used for the leak check: they
    only fall.

Exit codes: 0 = pass, 1 = the board failed a check, 2 = inconclusive (too few
cycles completed, e.g. an AI provider error or rate limit).

Usage (the serial monitor must be closed; uses real AI requests):
  python tools/live_gate.py                    # warm-up + 3 measured cycles
  python tools/live_gate.py --cycles 6
  python tools/live_gate.py --analyze live-gate-<stamp>.log   # no board needed
  python tools/live_gate.py --selftest                        # no board needed
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIVE_LOG = ROOT / "live.log"
CMD_FILE = ROOT / "cmd.in"

TOLERANCE_B = 2048        # ROADMAP-hardening A5: back within ~2 KB of the baseline
BEAT_MAX_GAP_MS = 10000   # the board prints BEAT every 5 s
MEASURED_CYCLES = 3
EXTRA_CYCLES = 2          # replacements for cycles a provider error cut short
# 181..360 characters, so it needs exactly two TTS requests (AI_TTS_CHUNK = 180).
SAY_TEXT = ("The lighthouse keeper climbed the spiral stairs every evening, counting "
            "each of the one hundred and twelve steps. At the top he lit the lamp that "
            "swept across the dark water. Ships far out at sea saw the beam and turned "
            "away safely.")

MARK = "[gate] "          # our own marker lines, written into the saved log


# --------------------------------------------------------------------------
# analysis: pure text in, verdict out (see --selftest)
# --------------------------------------------------------------------------
def parse_sample(text: str) -> dict | None:
    """One memory reading = the output of `info` + `audio`. None if incomplete."""
    out = {}
    for key, pat in (("heap", r"Free heap\s*: (\d+)"), ("psram", r"Free PSRAM\s*: (\d+)"),
                     ("min_heap", r"Min heap\s*: (\d+)"), ("min_psram", r"Min PSRAM\s*: (\d+)"),
                     ("wav", r"record\s*: \w+ \((\d+) bytes")):
        m = re.findall(pat, text)
        if not m:
            return None
        out[key] = [int(v) for v in m]
    return {"heap": max(out["heap"]),       # several `info` reads: ignore a brief dip
            "psram": max(out["psram"]) + out["wav"][-1],
            "wav": out["wav"][-1],
            "min_heap": min(out["min_heap"]), "min_psram": min(out["min_psram"])}


def cycle_problem(text: str) -> str | None:
    """None when the cycle ran to the end, else the first missing step."""
    for name, pat in (("speech-to-text", r"STT ok \("),
                      ("heap check before body free", r"heap integrity before body free: OK"),
                      ("text-to-speech", r"speech ok: \d+ B wav"),
                      ("voice reply playback", r"AI TTS WAV \d+ B"),
                      ("two-part answer", r"speak: part [2-9] \([\d.]+ s\) - last part")):
        if not re.search(pat, text):
            return name
    if len(re.findall(r"state = IDLE \(playback done\)", text)) < 2:
        return "playback to the end"
    return None


def analyze(log: str, want: int, tolerance: int = TOLERANCE_B) -> tuple[int, list[str]]:
    fails: list[str] = []
    notes: list[str] = []

    # -- whole-run checks: these are board faults whatever the providers did --
    for name, pat in (("heap corruption", r"heap integrity [^\n]*CORRUPT"),
                      ("WAV rejected", r"WAV parse failed[^\n]*"),
                      ("crash", r"CRASHED in AI job|PANIC[^\n]*|Guru Meditation[^\n]*"),
                      ("no reply from the board", r"\[gate\] no answer[^\n]*")):
        m = re.search(pat, log)
        if m:
            fails.append(f"{name}: {m.group(0).strip()}")

    stamps = [(int(t), tag) for t, tag in re.findall(r"^\[\s*(\d+) ms\] \[([\w-]+)\]", log, re.M)]
    for (a, _), (b, _) in zip(stamps, stamps[1:]):
        if b + 1000 < a:
            fails.append(f"board rebooted: its clock went from {a} ms back to {b} ms")
            break
    beats = [t for t, tag in stamps if tag == "BEAT"]
    gaps = [b - a for a, b in zip(beats, beats[1:])]
    if stamps and beats:
        gaps.append(stamps[-1][0] - beats[-1])
    if not beats:
        fails.append("no BEAT line at all")
    elif max(gaps) > BEAT_MAX_GAP_MS:
        fails.append(f"freeze: {max(gaps)} ms between BEAT lines (limit {BEAT_MAX_GAP_MS})")
    else:
        notes.append(f"longest BEAT gap {max(gaps)} ms")

    # -- cycles + leak check ------------------------------------------------
    parts = re.split(r"^\[gate\] cycle \d+ (start|sample)[^\n]*\n", log, flags=re.M)
    rows = []
    for i in range(1, len(parts) - 3, 4):
        if parts[i] != "start" or parts[i + 2] != "sample":
            return 2, notes + ["INCONCLUSIVE: log markers are out of order"]
        rows.append((cycle_problem(parts[i + 1]), parse_sample(parts[i + 3])))
    good = []
    for n, (problem, sample) in enumerate(rows, 1):
        if problem:
            notes.append(f"cycle {n}: incomplete, failed at: {problem}")
        elif not sample:
            notes.append(f"cycle {n}: memory reading incomplete")
        else:
            good.append((n, sample))
    if good:
        n0, base = good[0]
        notes.append("bytes; PSRAM is corrected for the kept WAV; change is against the warm-up")
        notes.append(f"{'cycle':>6} {'heap':>8} {'change':>7} {'PSRAM':>9} {'change':>7} "
                     f"{'WAV':>8} {'min heap':>9} {'min PSRAM':>10}")
        for n, s in good:
            notes.append(f"{n:>6} {s['heap']:>8} {s['heap'] - base['heap']:>+7} {s['psram']:>9} "
                         f"{s['psram'] - base['psram']:>+7} {s['wav']:>8} {s['min_heap']:>9} "
                         f"{s['min_psram']:>10}")
        if len(good) > 1:
            last = good[-1][1]
            for key, label in (("heap", "heap"), ("psram", "PSRAM")):
                lost = base[key] - last[key]
                if lost > tolerance:
                    fails.append(f"{label} leak: {lost} B lost over {len(good) - 1} cycles "
                                 f"(limit {tolerance})")
    if fails:
        return 1, notes + [f"FAIL  {f}" for f in fails]
    if len(good) < want + 1:
        return 2, notes + [f"INCONCLUSIVE: {max(len(good) - 1, 0)} of {want} measured cycles completed"]
    return 0, notes + [f"PASS  no leak over {len(good) - 1} cycles, no freeze, reboot, "
                       "heap corruption or rejected WAV"]


# --------------------------------------------------------------------------
# driving the board through the shared relay (one port owner)
# --------------------------------------------------------------------------
class Board:
    def __init__(self) -> None:
        subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                        str(ROOT / "kill_relay.ps1")], check=False)
        CMD_FILE.write_bytes(b"")
        LIVE_LOG.write_bytes(b"")
        self.relay = subprocess.Popen([sys.executable, str(ROOT / "tools" / "serial_relay.py")],
                                      cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.log: list[str] = []
        self.pos = 0

    def close(self) -> None:
        self.relay.kill()
        self.relay.wait()

    def mark(self, text: str) -> None:
        print(text, flush=True)
        self.log.append(f"{MARK}{text}\n")

    def drain(self) -> str:
        """New complete lines since the last call (also kept for the saved log)."""
        with open(LIVE_LOG, "rb") as f:
            f.seek(self.pos)
            data = f.read()
        data = data[:data.rfind(b"\n") + 1]
        self.pos += len(data)
        text = data.decode("utf-8", "replace").replace("\r", "")
        self.log.append(text)
        return text

    def wait(self, pattern: str, timeout: float, what: str) -> bool:
        seen, end = "", time.time() + timeout
        while time.time() < end:
            seen += self.drain()
            if re.search(pattern, seen):
                return True
            time.sleep(0.2)
        self.mark(f"no answer: waited {timeout:.0f} s for {what}")
        return False

    def send(self, line: str) -> None:
        self.drain()
        with open(CMD_FILE, "ab") as f:
            f.write(line.encode() + b"\n")

    def settle(self, seconds: float) -> None:
        end = time.time() + seconds
        while time.time() < end:
            self.drain()
            time.sleep(0.2)

    def sample(self) -> bool:
        self.settle(6)                        # happy face over, sockets closed
        for _ in range(3):
            self.send("info")
            if not self.wait(r"Reset\s*: [^\n]*\n(?:[^\n]*\n)*?=====", 10, "info"):
                return False
            self.settle(1.5)
        self.send("audio")
        ok = self.wait(r"record\s*: \w+ \(\d+ bytes", 10, "audio")
        self.settle(1)
        return ok

    def cycle(self) -> bool:
        self.send("record")
        if not self.wait(r"state = IDLE \(", 150, "the voice cycle to finish"):
            return False
        self.settle(2)
        self.send("say " + SAY_TEXT)
        return self.wait(r"state = IDLE \(", 120, "the two-part answer to finish")


def run(cycles: int) -> int:
    board = Board()
    try:
        if board.wait(r"\[BEAT\] alive", 30, "the board's BEAT line"):
            done, n = 0, 0
            while done < cycles + 1 and n < cycles + 1 + EXTRA_CYCLES:
                n += 1
                board.mark(f"cycle {n} start" + (" (warm-up)" if done == 0 else ""))
                first = len(board.log)
                alive = board.cycle()
                problem = cycle_problem("".join(board.log[first:]))
                board.mark(f"cycle {n} sample" + (f" - incomplete: {problem}" if problem else ""))
                if not board.sample() or not alive:
                    break
                done += problem is None
    finally:
        board.close()
    log = "".join(board.log)
    out = ROOT / time.strftime("live-gate-%Y%m%d-%H%M%S.log")
    out.write_text(log, encoding="utf-8")
    return report(log, cycles, out.name)


def report(log: str, cycles: int, name: str) -> int:
    fw = re.search(r"Firmware\s*: (.+)", log)
    print(f"\n=== live gate: {name} ===\n{fw.group(1) if fw else 'firmware unknown'}")
    code, lines = analyze(log, cycles)
    print("\n".join(lines))
    return code


# --------------------------------------------------------------------------
# offline self-test: the gate must FAIL on each bug it exists to catch
# --------------------------------------------------------------------------
def fake_log(leak_psram=0, leak_heap=0, bad_cycle=0, extra="", freeze=False, reboot=False) -> str:
    t, out = 1000, []
    for n in range(1, 5):
        wav = 40000 + 70000 * (n % 3)          # the kept WAV changes size every cycle
        out.append(f"[gate] cycle {n} start\n")
        for i in range(8):
            t += 60000 if freeze and (n, i) == (3, 4) else 5000
            if reboot and (n, i) == (3, 4):
                t = 500
            out.append(f"[{t:6d} ms] [BEAT] alive\n")
        out.append(f"[{t:6d} ms] [AI] heap integrity before body free: OK\n"
                   f"[{t:6d} ms] [AI] STT ok (openai): code 200\n")
        if n != bad_cycle:
            out.append(f"[{t:6d} ms] [AI] speech ok: 61510 B wav\n"
                       f"[{t:6d} ms] [AI] AI TTS WAV 40998 B (0.76 s) -> SPEAK\n"
                       f"[{t:6d} ms] [LED] state = IDLE (playback done)\n"
                       f"[{t:6d} ms] [AI] speak: part 2 (7.2 s) - last part\n"
                       f"[{t:6d} ms] [LED] state = IDLE (playback done)\n")
        if n == 3:
            out.append(extra)
        out.append(f"[gate] cycle {n} sample\n"
                   f"Free heap  : {73576 - leak_heap * n} bytes\n"
                   f"Free PSRAM : {8174000 - wav - leak_psram * n} bytes\n"
                   f"Min heap   : 20040 bytes (lowest since boot)\n"
                   f"Min PSRAM  : 5737648 bytes (lowest since boot)\n"
                   f"audio status:\n  record : available ({wav} bytes, 16000 Hz)\n")
    return "".join(out)


def selftest() -> int:
    cases = (("clean run, WAV size varies", {}, 0, "PASS"),
             ("small PSRAM drift", {"leak_psram": 500}, 0, "PASS"),
             ("PSRAM leak", {"leak_psram": 8192}, 1, "PSRAM leak"),
             ("heap leak", {"leak_heap": 1000}, 1, "heap leak"),
             ("freeze", {"freeze": True}, 1, "freeze"),
             ("reboot", {"reboot": True}, 1, "rebooted"),
             ("corrupt heap", {"extra": "[ 1 ms] heap integrity after x: CORRUPT\n"}, 1, "corruption"),
             ("bad WAV", {"extra": "WAV parse failed - reply 9 B, hdr: 00\n"}, 1, "WAV rejected"),
             ("board stopped answering", {"extra": "[gate] no answer: waited 10 s\n"}, 1, "no reply"),
             ("provider error", {"bad_cycle": 3}, 2, "INCONCLUSIVE"))
    bad = 0
    for name, kw, want, text in cases:
        code, lines = analyze(fake_log(**kw), 3)
        ok = code == want and any(text in ln for ln in lines)
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: exit {code}")
        if not ok:
            print("     " + "\n     ".join(lines))
    if not 180 < len(SAY_TEXT) <= 360:
        bad += 1
        print("FAIL SAY_TEXT no longer needs two TTS parts")
    print("selftest:", "FAIL" if bad else "OK")
    return 1 if bad else 0


def main() -> int:
    ap = argparse.ArgumentParser(description="Live leak + regression gate (A5 + B5).")
    ap.add_argument("--cycles", type=int, default=MEASURED_CYCLES, help="measured cycles after the warm-up")
    ap.add_argument("--analyze", metavar="LOG", help="re-check a saved log, no board needed")
    ap.add_argument("--selftest", action="store_true", help="check the checks, no board needed")
    args = ap.parse_args()
    if args.cycles < 1:
        ap.error("--cycles must be at least 1")
    if args.selftest:
        return selftest()
    if args.analyze:
        path = Path(args.analyze)
        return report(path.read_text(encoding="utf-8"), args.cycles, path.name)
    return run(args.cycles)


if __name__ == "__main__":
    sys.exit(main())
