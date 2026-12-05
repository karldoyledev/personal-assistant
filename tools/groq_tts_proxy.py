#!/usr/bin/env python3
"""groq_tts_proxy.py - OpenAI-shaped TTS endpoint: Groq Orpheus, time-stretched.

A/B experiment tool (2026-12-05): the user's by-ear verdict on Groq Orpheus is
"robotic / sounds wrong" while Azure + GCP neural voices are "natural". The
quantified root-cause (ROADMAP-voice §3.3) is SLOW CADENCE + low consonant
frication. This proxy lets the board hear the SAME Groq render at a faster,
pitch-preserving tempo - so the question "is it only the speed that's wrong?"
gets a real answer with zero firmware change:

    POST /v1/audio/speech      {model, input, voice, ...} -> audio/wav
                                 (16 kHz mono, time-stretched --speed x)
    GET  /                     help
    GET  /ping                 "pong"

It fetches the render from Groq (tiny sync 16 kHz WAV, same body the firmware
already posts) and runs a PHASE VOCODER time-stretch on it (STFT/OLA with phase
propagation: alpha>1 shortens the clip while preserving pitch - no chipmunk).
--speed default 2.0 (2x faster).

Point the board at it:

    python tools/groq_tts_proxy.py --port 8003 --speed 2.0
    apitts http://<this PC's LAN IP>:8003/v1
    voice troy
    ttshint none                 (keep the render unpolluted; we stretch after)

The Groq key is read from the git-ignored src/secrets.h (MODEL_KEY_GROQ) or
$GROQ_API_KEY. NOTE: Groq's CDN returns HTTP 403 (Cloudflare 1010) to Python's
default urllib User-Agent, so the proxy sends a browser-ish UA; the board's own
HTTP client is not affected.
"""

import argparse
import io
import json
import os
import re
import socket
import struct
import urllib.request
import urllib.error
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

import numpy as np

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GROQ_URL = "https://api.groq.com/openai/v1/audio/speech"
GROQ_MODEL = "canopylabs/orpheus-v1-english"
UA = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
      "(KHTML, like Gecko) Chrome/119.0 Safari/537.36 ESP32-Display-groq-proxy/0.1")


def load_groq_key():
    """MODEL_KEY_GROQ from the git-ignored src/secrets.h, else env, else None."""
    env = os.environ.get("GROQ_API_KEY")
    if env:
        return env
    try:
        with open(os.path.join(REPO, "src", "secrets.h"), encoding="utf-8",
                  errors="replace") as f:
            txt = f.read()
        m = re.search(r'#define\s+MODEL_KEY_GROQ\s+"([^"]+)"', txt)
        return m.group(1) if m else None
    except OSError:
        return None


def time_stretch(x, alpha):
    """Phase-vocoder time-stretch. alpha>1 = shorter/faster, pitch preserved.

    STFT with analysis hop Ha, per-bin phase-unwrapped instantaneous frequency,
    resynthesized at synthesis hop Hs = Ha/alpha (classic Dolson-style PV).
    Returns a numpy float64 mono array. Calibrated on a 440 Hz tone: 2x stretch
    gives exactly half the duration at 440 Hz.
    """
    N = 1024
    Ha = N // 8
    Hs = Ha / alpha
    win = np.hanning(N)
    pad = N * 2
    xa = np.concatenate([np.zeros(pad), np.asarray(x, dtype=float),
                         np.zeros(pad)])
    n_frames = int(np.floor((len(xa) - N) / Ha)) + 1
    freqs = np.fft.rfftfreq(N)
    out = np.zeros(int(np.floor((n_frames - 1) * Hs)) + N + 64)
    norm = np.zeros_like(out)
    prev_ph = None
    syn_phase = None
    for m in range(n_frames):
        start = m * Ha
        spec = np.fft.rfft(xa[start:start + N] * win)
        ph = np.angle(spec)
        if m > 0:
            delta = ph - prev_ph - 2 * np.pi * freqs * Ha
            delta = (delta + np.pi) % (2 * np.pi) - np.pi
            inst = freqs + delta / (2 * np.pi * Ha)
            syn_phase = syn_phase + 2 * np.pi * inst * Hs
        else:
            syn_phase = ph
        s = np.fft.irfft(np.abs(spec) * np.exp(1j * syn_phase), N) * win
        spos = int(round(m * Hs))
        out[spos:spos + N] += s
        norm[spos:spos + N] += win * win
        prev_ph = ph
    nz = norm > 1e-9
    out[nz] /= norm[nz]
    return out[pad - N // 2: pad - N // 2 + int(len(x) / alpha)]


def wav_to_pcm(wav):
    """Parse a 16-bit PCM mono WAV (Groq may include LIST/INFO chunks before
    data) -> (pcm float64, rate)."""
    off = 12
    rate = 16000
    while off + 8 <= len(wav):
        cid = wav[off:off + 4]
        size = struct.unpack("<I", wav[off + 4:off + 8])[0]
        if cid == b"fmt " and size >= 16:
            rate = struct.unpack("<I", wav[off + 12:off + 16])[0]
        if cid == b"data":
            pcm = wav[off + 8:off + 8 + size]
            break
        off += 8 + size + (size & 1)
    else:
        pcm = wav
    x = np.frombuffer(pcm[:len(pcm) // 2 * 2], dtype="<i2").astype(np.float64)
    return x, rate


def pcm_to_wav(x, rate):
    """float64 mono PCM -> 16-bit PCM WAV bytes (44-byte canonical header)."""
    x = np.clip(np.rint(x), -32768, 32767).astype("<i2")
    byte_rate = rate * 2
    hdr = struct.pack("<4sI4s4sIHHIIHH4sI",
                      b"RIFF", 36 + len(x.tobytes()), b"WAVE",
                      b"fmt ", 16, 1, 1, rate, byte_rate, 2, 16,
                      b"data", len(x.tobytes()))
    return hdr + x.tobytes()


def groq_synth(key, text):
    """Groq Orpheus TTS -> (pcm float64, rate)."""
    body = json.dumps({"model": GROQ_MODEL, "input": text, "voice": "troy",
                       "response_format": "wav", "sample_rate": 16000}).encode()
    req = urllib.request.Request(GROQ_URL, data=body)
    req.add_header("Content-Type", "application/json")
    req.add_header("Authorization", "Bearer " + key)
    req.add_header("User-Agent", UA)
    with urllib.request.urlopen(req, timeout=90) as r:
        return wav_to_pcm(r.read())


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def _send(self, code, ctype, body):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        path = urlparse(self.path).path
        if path == "/ping":
            self._send(200, "text/plain", b"pong")
        else:
            self._send(200, "text/html",
                       b"<h1>groq_tts_proxy</h1><p>POST /v1/audio/speech "
                       b"{input} -&gt; Orpheus render time-stretched x"
                       b"%d</p>" % server_speed)

    def do_POST(self):
        path = urlparse(self.path).path
        raw = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if path != "/v1/audio/speech":
            self._send(404, "text/plain", b"not found\n")
            return
        try:
            body = json.loads(raw)
        except ValueError:
            self._send(400, "application/json", b'{"error":"bad json"}')
            return
        text = body.get("input", "")
        if not text:
            self._send(400, "application/json", b'{"error":"empty input"}')
            return
        if not server_key:
            self._send(502, "text/plain",
                       b"no GROQ_API_KEY / MODEL_KEY_GROQ configured\n")
            print("[groq] NO KEY configured - refusing")
            return
        print("[groq] text=%r (%d chars) -> stretch x%.2f"
              % (text[:60], len(text), server_speed))
        try:
            x, rate = groq_synth(server_key, text)
        except urllib.error.HTTPError as e:
            detail = e.read(200)[:200]
            print("[groq] HTTP %d: %s" % (e.code, detail))
            self._send(502, "application/json",
                       json.dumps({"error": "groq %d" % e.code}).encode())
            return
        except Exception as e:                 # noqa: BLE001 - proxy boundary
            print("[groq] ERROR %r" % (e,))
            self._send(502, "text/plain", b"groq call failed\n")
            return
        ms_before = len(x) * 1000.0 / rate
        y = time_stretch(x, server_speed)
        ms_after = len(y) * 1000.0 / rate
        wav = pcm_to_wav(y, rate)
        print("[groq] %d ms -> %d ms (x%.2f), %d B"
              % (round(ms_before), round(ms_after), server_speed, len(wav)))
        self._send(200, "audio/wav", wav)


server_key = None
server_speed = 2.0


def main():
    global server_key, server_speed
    ap = argparse.ArgumentParser(
        description="Groq Orpheus TTS proxy with pitch-preserving time-stretch")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=8003)
    ap.add_argument("--speed", type=float, default=2.0,
                    help="time-stretch factor (2.0 = twice as fast)")
    args = ap.parse_args()
    server_key = load_groq_key()
    server_speed = args.speed
    if not server_key:
        print("WARNING: no Groq key found - set GROQ_API_KEY or fill "
              "MODEL_KEY_GROQ in src/secrets.h")

    server = ThreadingHTTPServer((args.host, args.port), Handler)
    ips = [ip for ip in socket.gethostbyname_ex(socket.gethostname())[2]
           if not ip.startswith("127.")]
    base = "http://%s:%d/v1" % (ips[0] if ips else "<ip>", args.port)
    print("groq_tts_proxy (x%.2f speed) listening on %s:%d"
          % (args.speed, args.host, args.port))
    print("  on the board:  apitts %s" % base)
    print("                 voice troy | ttshint none (we stretch AFTER the render)")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nstopped")


if __name__ == "__main__":
    main()
