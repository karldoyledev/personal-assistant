#!/usr/bin/env python3
"""S3 network-module companion: tiny LAN HTTP server for on-hardware tests.

The board (ESP32-Display S3/S5/S6 firmware) is pointed at this server with:

    api http://<this PC's LAN IP>:<port>          (S6 AI pipeline base)

A push-to-talk session then runs the S6 pipeline as three calls, each served
here with canned-but-valid responses so the board's full STT -> LLM -> TTS
flow works on the LAN with no cloud key:

    POST /v1/audio/transcriptions   multipart(file) -> {"text": ...}   (STT)
    POST /v1/chat/completions       JSON           -> {"choices":[...]} (LLM)
    POST /v1/audio/speech           JSON           -> audio/wav          (TTS)

Plus the original S3 diagnostic routes:

    GET  /ping          -> 200 "pong"                       (network probe)
    GET  /tts.wav       -> a canned 1 s 440 Hz WAV          (download test)
    GET  /              -> this help page
    POST /upload        -> echoes the uploaded WAV back      (raw POST test)

There is no TLS here on purpose - the board uses plain HTTP for the LAN test.

Run:  python tools/echo_server.py            (default host 0.0.0.0, port 8000)
"""

import argparse
import email.parser
import io
import math
import socket
import struct
import wave
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse


def make_wav(seconds=1.0, rate=16000, freq=440):
    """A tiny 16-bit mono WAV: `seconds` of a sine at `freq` Hz."""
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        n = int(rate * seconds)
        frames = bytearray()
        for i in range(n):
            v = int(0x7FFF * math.sin(2 * math.pi * freq * i / rate))
            frames += struct.pack("<h", v)
        w.writeframes(bytes(frames))
    return buf.getvalue()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass  # we print our own, prettier, lines

    def _send(self, code, ctype, body):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    # -- GET -----------------------------------------------------------
    def do_GET(self):
        path = urlparse(self.path).path
        if path == "/ping":
            print("[server] GET /ping -> pong")
            self._send(200, "text/plain", b"pong")
        elif path == "/tts.wav":
            data = make_wav()
            print("[server] GET /tts.wav -> canned 1s 440Hz WAV (%d B)" % len(data))
            self._send(200, "audio/wav", data)
        elif path == "/":
            body = (
                "<html><head><title>S3 echo server</title></head><body>"
                "<h1>ESP32-Display S3 verification server</h1>"
                "<p>POST <b>/upload</b> with a multipart <b>file</b> part "
                "(&quot;audio/wav&quot;) to get it echoed back.</p>"
                "<p>GET <b>/ping</b> and <b>/tts.wav</b> for quick probes.</p>"
                "</body></html>"
            ).encode()
            self._send(200, "text/html", body)
        else:
            self._send(404, "text/plain", b"not found\n")

    # -- POST ----------------------------------------------------------
    def do_POST(self):
        path = urlparse(self.path).path
        raw_len = int(self.headers.get("Content-Length", 0))
        raw = self.rfile.read(raw_len)
        ctype = self.headers.get("Content-Type", "")
        print("[server] POST %s | %d B | %s" % (path, raw_len, ctype[:70]))

        payload = None
        if "multipart/form-data" in ctype and "boundary=" in ctype:
            # Reuse Python's MIME machinery: wrap the raw body in a minimal
            # header block so BytesParser splits the parts by the boundary.
            hdr = ("MIME-Version: 1.0\r\nContent-Type: %s\r\n\r\n" % ctype).encode()
            msg = email.parser.BytesParser().parsebytes(hdr + raw)
            for part in msg.walk():
                if part.is_multipart():
                    continue  # the container itself - dig for the file part
                name = part.get_param("name")
                fname = part.get_filename()
                ptype = part.get_content_type()
                if name == "file" or (fname and ptype == "audio/wav"):
                    payload = part.get_payload(decode=True)
                    print("[server]   file part %r | %d B | %s"
                          % (fname, len(payload) if payload else 0, ptype))
                    break

        if path.startswith("/v1/audio/transcriptions"):
            print("[server] -> STT: canned transcript")
            self._send(200, "application/json",
                       b'{"text":"What is the capital of France?"}')
        elif path.startswith("/v1/chat/completions"):
            print("[server] -> LLM: canned assistant reply")
            self._send(200, "application/json",
                       b'{"choices":[{"message":{"role":"assistant",'
                       b'"content":"The capital of France is Paris."}}]}')
        elif path.startswith("/v1/audio/speech"):
            data = make_wav(1.5, 16000, 523)     # C5, distinguishable tone
            print("[server] -> TTS: canned 1.5s 523Hz WAV (%d B)" % len(data))
            self._send(200, "audio/wav", data)
        elif path.startswith("/upload"):
            if not payload:
                payload = make_wav()
                print("[server]   no file part -> canned 1s 440Hz WAV")
            print("[server] -> 200, echoing %d B back as audio/wav" % len(payload))
            self._send(200, "audio/wav", payload)
        else:
            self._send(404, "text/plain", b"not found\n")


def main():
    ap = argparse.ArgumentParser(description="S3 verification echo server")
    ap.add_argument("--host", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=8000)
    args = ap.parse_args()

    server = ThreadingHTTPServer((args.host, args.port), Handler)
    ips = [ip for ip in socket.gethostbyname_ex(socket.gethostname())[2]
           if not ip.startswith("127.")]
    print("echo server listening on %s:%d" % (args.host, args.port))
    base = "http://%s:%d" % (ips[0] if ips else "<ip>", args.port)
    print("  on the board, use:  api %s   (S6 AI pipeline)" % base)
    print("            (raw POST test: post %s/upload)" % base)
    print("  probes:  ping  |  http %s/ping  |  http %s/tts.wav" % (base, base))
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nstopped")


if __name__ == "__main__":
    main()
