#!/usr/bin/env python3
"""gcp_tts_proxy.py - OpenAI-shaped TTS endpoint backed by Google Cloud TTS.

The board's TTS hop POSTs OpenAI JSON to whatever `apitts` points at; this
tiny server converts that to Google Cloud TTS's `text:synthesize` REST call
and returns a board-ready WAV. Same trick as tools/azure_tts_proxy.py - gives
the board a second natural voice source (free ~1M chars/mo on Neural2) with
NO firmware change:

    POST /v1/audio/speech      {model, input, voice, ...} -> audio/wav
                                 (LINEAR16 @ 16000 Hz = the board's I2S rate)
    GET  /                     help
    GET  /ping                 "pong"

Run it on the PC (same LAN as the board), then point the board at it:

    python tools/gcp_tts_proxy.py --port 8002
    apitts http://<this PC's LAN IP>:8002/v1
    voice en-US-Neural2-F      (short aliases: neural2f / neural2c / neural2j / ...)
    ttshint none               (GCP would speak [bracket] tags literally)

Google Cloud TTS returns `{"audioContent":"<base64>"}`. Empirically (verified
live 2026-12-05) the payload is already a valid RIFF/WAVE container at the
requested LINEAR16 16 kHz; the proxy passes it through when the fmt chunk
really says 16 kHz / mono / 16-bit and otherwise wraps the raw PCM in a
canonical 44-byte header - either way the board's normalizer sees a clean WAV.

The key is read from the git-ignored src/secrets.h (MODEL_KEY_GCP), the env
var GCP_TTS_KEY (or GOOGLE_TTS_KEY), or SECRETS.md (label-anchored) - never
baked into this file.
"""

import argparse
import base64
import json
import os
import re
import socket
import struct
import urllib.request
import urllib.error
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Short alias -> full GCP voice name (board `voice` field holds <= 15 chars + NUL,
# so full names like en-US-Neural2-F fit exactly; aliases are easier to type).
# Full names pass through as-is; anything not in here is passed through verbatim.
VOICES = {
    "neural2f": "en-US-Neural2-F",
    "neural2c": "en-US-Neural2-C",
    "neural2j": "en-US-Neural2-J",
    "neural2a": "en-US-Neural2-A",
    "neural2d": "en-US-Neural2-D",
    "neural2e": "en-US-Neural2-E",
    "neural2g": "en-US-Neural2-G",
    "neural2h": "en-US-Neural2-H",
    "neural2i": "en-US-Neural2-I",
    "neural2m": "en-US-Neural2-M",
    "neural2b-uk": "en-GB-Neural2-B",
    "standardc": "en-US-Standard-C",
}
DEFAULT_VOICE = "en-US-Neural2-F"


def full_voice(short):
    """Resolve a board `voice` value to a full GCP voice name."""
    if not short:
        return DEFAULT_VOICE
    return VOICES.get(short.strip().lower(), short.strip())


def voice_language(voice):
    """en-US-Neural2-F -> en-US (first two dash-separated segments)."""
    parts = voice.split("-")
    return "%s-%s" % (parts[0], parts[1]) if len(parts) >= 2 else "en-US"


def load_gcp_key():
    """GCP TTS key from (1) env GCP_TTS_KEY/GOOGLE_TTS_KEY, (2) src/secrets.h
    MODEL_KEY_GCP, (3) label-anchored SECRETS.md (like the Persona Lab:
    the AIza... prefix also matches a Gemini key, so the label is required)."""
    for env in ("GCP_TTS_KEY", "GOOGLE_TTS_KEY"):
        v = os.environ.get(env)
        if v:
            return v
    try:
        with open(os.path.join(REPO, "src", "secrets.h"), encoding="utf-8",
                  errors="replace") as f:
            txt = f.read()
        m = re.search(r'#define\s+MODEL_KEY_GCP\s+"([^"]+)"', txt)
        if m and m.group(1):
            return m.group(1)
    except OSError:
        pass
    try:
        with open(os.path.join(REPO, "SECRETS.md"), encoding="utf-8",
                  errors="replace") as f:
            txt = f.read()
        m = re.search(r"Google Cloud TTS key:\s*`?([A-Za-z0-9_-]{30,})", txt)
        return m.group(1) if m else None
    except OSError:
        return None


# Expected board format: 16 kHz, mono, 16-bit PCM.
WAV_RATE = 16000
WAV_CHANNELS = 1
WAV_BITS = 16

# GCP `text:synthesize` returns base64 `audioContent`. Empirically (live,
# 2026-12-05) that bytes payload is ALREADY a RIFF/WAVE container (first bytes
# "RIFF....WAVE") at the requested 16 kHz — pass it through verbatim when its
# fmt chunk really says 16 kHz/mono/16-bit. The docs describe LINEAR16 as raw
# PCM, so also handle that case by wrapping in a canonical 44-byte header.
def wrap_pcm_wav(pcm):
    """Wrap raw little-endian PCM16 bytes in a 44-byte RIFF/WAVE header."""
    byte_rate = WAV_RATE * WAV_CHANNELS * WAV_BITS // 8
    block_align = WAV_CHANNELS * WAV_BITS // 8
    hdr = struct.pack(
        "<4sI4s4sIHHIIHH4sI",
        b"RIFF", 36 + len(pcm), b"WAVE",
        b"fmt ", 16, 1, WAV_CHANNELS, WAV_RATE, byte_rate, block_align,
        WAV_BITS, b"data", len(pcm))
    return hdr + pcm


def ensure_board_wav(payload):
    """Return (wav_bytes, desc): pass through a real 16k/mono/16-bit WAV, or
    wrap raw PCM if the provider returned no container. Raises on a WAV whose
    fmt does not match the board format (firmware would misplay or reject)."""
    if payload[:4] == b"RIFF" and payload[8:12] == b"WAVE":
        off = 12
        while off + 8 <= len(payload):
            cid = payload[off:off + 4]
            size = struct.unpack("<I", payload[off + 4:off + 8])[0]
            if cid == b"fmt " and size >= 16:
                aformat = struct.unpack("<H", payload[off + 8:off + 10])[0]
                fmt_channel = struct.unpack("<H", payload[off + 10:off + 12])[0]
                fmt_rate = struct.unpack("<I", payload[off + 12:off + 16])[0]
                bits = struct.unpack("<H", payload[off + 22:off + 24])[0]
                if (aformat == 1 and fmt_rate == WAV_RATE
                        and fmt_channel == WAV_CHANNELS
                        and bits == WAV_BITS):
                    return payload, "passthrough (PCM fmt 16k/mono/16bit)"
                raise ValueError(
                    "GCP returned unexpected fmt tag=%d %d Hz/%d ch/%d-bit"
                    % (aformat, fmt_rate, fmt_channel, bits))
            off += 8 + size + (size & 1)
        raise ValueError("WAV container lacked a fmt chunk")
    return wrap_pcm_wav(payload), "wrapped raw PCM in 44-byte header"


def gcp_synth(key, voice, text):
    """GCP Speech text:synthesize -> board-ready 16 kHz mono 16-bit WAV bytes."""
    full = full_voice(voice)
    body = {
        "input": {"text": text},
        "voice": {"languageCode": voice_language(full), "name": full},
        "audioConfig": {
            "audioEncoding": "LINEAR16",
            "sampleRateHertz": WAV_RATE,
        },
    }
    url = ("https://texttospeech.googleapis.com/v1/text:synthesize?key=%s"
           % key)
    req = urllib.request.Request(url, data=json.dumps(body).encode("utf-8"))
    req.add_header("Content-Type", "application/json")
    req.add_header("User-Agent", "ESP32-Display-gcp-tts-proxy/0.1")
    with urllib.request.urlopen(req, timeout=90) as r:
        reply = json.loads(r.read().decode("utf-8"))
    audio = reply.get("audioContent")
    if not audio:
        raise ValueError("GCP reply had no audioContent (keys: %s)"
                          % sorted(reply.keys()))
    return ensure_board_wav(base64.b64decode(audio))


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
                       b"<h1>gcp_tts_proxy</h1><p>POST /v1/audio/speech "
                       b"{input, voice} -&gt; 16 kHz mono WAV</p>")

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
        voice = body.get("voice", "") or DEFAULT_VOICE
        if not server_key:
            self._send(
                502, "text/plain",
                b"no GCP key - set GCP_TTS_KEY / GOOGLE_TTS_KEY, or fill "
                b"MODEL_KEY_GCP in src/secrets.h (SECRETS.md also read)\n")
            print("[gcp] NO KEY configured - refusing")
            return
        print("[gcp] voice=%s text=%r (%d chars)"
              % (full_voice(voice), text[:60], len(text)))
        try:
            wav, desc = gcp_synth(server_key, voice, text)
        except urllib.error.HTTPError as e:
            detail = e.read(200)[:200]
            print("[gcp] HTTP %d: %s" % (e.code, detail))
            self._send(502, "application/json",
                       json.dumps({"error": "gcp %d" % e.code}).encode())
            return
        except ValueError as e:
            print("[gcp] ERROR %s" % e)
            self._send(502, "text/plain", b"gcp reply not board-playable\n")
            return
        except Exception as e:                 # noqa: BLE001 - proxy boundary
            print("[gcp] ERROR %r" % (e,))
            self._send(502, "text/plain", b"gcp call failed\n")
            return
        print("[gcp] %s -> %d B wav" % (desc, len(wav)))
        self._send(200, "audio/wav", wav)


server_key = None


def main():
    global server_key
    ap = argparse.ArgumentParser(description="Google Cloud TTS proxy for the board")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=8002)
    args = ap.parse_args()
    server_key = load_gcp_key()
    if not server_key:
        print("WARNING: no GCP key found - set GCP_TTS_KEY / GOOGLE_TTS_KEY or "
              "fill MODEL_KEY_GCP in src/secrets.h (SECRETS.md also read)")

    server = ThreadingHTTPServer((args.host, args.port), Handler)
    ips = [ip for ip in socket.gethostbyname_ex(socket.gethostname())[2]
           if not ip.startswith("127.")]
    base = "http://%s:%d/v1" % (ips[0] if ips else "<ip>", args.port)
    print("gcp_tts_proxy listening on %s:%d" % (args.host, args.port))
    print("  on the board:  apitts %s" % base)
    print("                 voice en-US-Neural2-F|neural2c|neural2j|neural2a|...")
    print("                 ttshint none   (GCP would speak bracket tags literally)")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nstopped")


if __name__ == "__main__":
    main()

