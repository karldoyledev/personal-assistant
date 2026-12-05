#!/usr/bin/env python3
"""azure_tts_proxy.py - OpenAI-shaped TTS endpoint backed by Azure Speech.

Lets the board use Azure neural TTS with NO firmware change: the firmware's TTS
hop POSTs OpenAI JSON to whatever `apitts` points at; this tiny server converts
that to Azure Speech's SSML REST call and returns the WAV.

    POST /v1/audio/speech      {model, input, voice, ...} -> audio/wav
                                 (riff-16khz-16bit-mono-pcm = board-ready 16 kHz)
    GET  /                     help
    GET  /ping                 "pong"

Point the board at it (run this on the PC on the same LAN):

    apitts http://<this PC's LAN IP>:8001/v1
    voice EmmaNeural            (short names: emma/jenny/guy/aria/tony -> en-US-<Name>Neural)
    ttshint none                (Azure ignores bracket tags - they would be spoken!)

The Azure Speech subscription key is read from the git-ignored src/secrets.h
(MODEL_KEY_AZURE) or $AZURE_SPEECH_KEY. The voice/region are configurable:

    python tools/azure_tts_proxy.py --region northeurope --port 8001
"""

import argparse
import json
import os
import re
import socket
import urllib.request
import urllib.error
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def load_azure_key():
    """MODEL_KEY_AZURE from the git-ignored src/secrets.h, else env, else None."""
    env = os.environ.get("AZURE_SPEECH_KEY")
    if env:
        return env
    try:
        with open(os.path.join(REPO, "src", "secrets.h"), encoding="utf-8",
                  errors="replace") as f:
            txt = f.read()
        m = re.search(r'#define\s+MODEL_KEY_AZURE\s+"([^"]+)"', txt)
        return m.group(1) if m else None
    except OSError:
        return None


# Short voice name -> full Azure neural voice. Any other value is passed
# through; if it has no explicit locale it gets the en-US- prefix.
VOICES = {
    "emma": "en-US-EmmaNeural",
    "jenny": "en-US-JennyNeural",
    "guy": "en-US-GuyNeural",
    "aria": "en-US-AriaNeural",
    "tony": "en-US-TonyNeural",
    "davis": "en-US-DavisNeural",
    "ava": "en-US-AvaNeural",
    "steffan": "en-US-SteffanNeural",
}


def full_voice(short):
    if not short:
        return VOICES["emma"]
    if short in VOICES:
        return VOICES[short]
    if "-" in short:                      # already locale-prefixed
        return short
    return "en-US-" + short


SSML_TMPL = ("<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' "
             "xml:lang='{locale}'><voice name='{voice}'>{text}</voice></speak>")


def escape_xml(text):
    return (text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;"))


def azure_synth(key, region, voice, text):
    """Azure Speech REST TTS -> board-ready 16 kHz mono PCM WAV bytes."""
    full = full_voice(voice)
    locale = full.split("-", 2)
    loc = ("%s-%s" % (locale[0], locale[1])) if len(locale) >= 2 else "en-US"
    ssml = SSML_TMPL.format(locale=loc, voice=full, text=escape_xml(text))
    url = "https://%s.tts.speech.microsoft.com/cognitiveservices/v1" % region
    req = urllib.request.Request(url, data=ssml.encode("utf-8"))
    req.add_header("Ocp-Apim-Subscription-Key", key)
    req.add_header("Content-Type", "application/ssml+xml")
    req.add_header("X-Microsoft-OutputFormat", "riff-16khz-16bit-mono-pcm")
    req.add_header("User-Agent", "ESP32-Display-azure-tts-proxy/0.1")
    with urllib.request.urlopen(req, timeout=90) as r:
        return r.read()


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
                       b"<h1>azure_tts_proxy</h1><p>POST /v1/audio/speech "
                       b"{input, voice} -&gt; 16 kHz WAV</p>")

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
        voice = body.get("voice", "") or "emma"
        if not server_key:
            self._send(502, "text/plain",
                       b"no AZURE_SPEECH_KEY / MODEL_KEY_AZURE configured\n")
            print("[azure] NO KEY configured - refusing")
            return
        print("[azure] voice=%s text=%r (%d chars)"
              % (full_voice(voice), text[:60], len(text)))
        try:
            wav = azure_synth(server_key, server_region, voice, text)
        except urllib.error.HTTPError as e:
            detail = e.read(200)[:200]
            print("[azure] HTTP %d: %s" % (e.code, detail))
            self._send(502, "application/json",
                       json.dumps({"error": "azure %d" % e.code}).encode())
            return
        except Exception as e:                 # noqa: BLE001 - proxy boundary
            print("[azure] ERROR %r" % (e,))
            self._send(502, "text/plain", b"azure call failed\n")
            return
        print("[azure] -> %d B wav" % len(wav))
        self._send(200, "audio/wav", wav)


server_key = None
server_region = "northeurope"


def main():
    global server_key, server_region
    ap = argparse.ArgumentParser(description="Azure TTS proxy for the board")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=8001)
    ap.add_argument("--region", default="northeurope")
    args = ap.parse_args()
    server_key = load_azure_key()
    server_region = args.region
    if not server_key:
        print("WARNING: no Azure Speech key found - set AZURE_SPEECH_KEY or "
              "fill MODEL_KEY_AZURE in src/secrets.h")

    server = ThreadingHTTPServer((args.host, args.port), Handler)
    ips = [ip for ip in socket.gethostbyname_ex(socket.gethostname())[2]
           if not ip.startswith("127.")]
    base = "http://%s:%d/v1" % (ips[0] if ips else "<ip>", args.port)
    print("azure_tts_proxy (%s) listening on %s:%d" % (args.region, args.host, args.port))
    print("  on the board:  apitts %s" % base)
    print("                 voice emma|jenny|guy|aria|tony|davis|ava|steffan")
    print("                 ttshint none   (Azure would speak bracket tags literally)")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nstopped")


if __name__ == "__main__":
    main()
