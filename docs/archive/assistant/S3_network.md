# S3 — Network module (WiFi + TLS HTTP client)

## Goal
Give the assistant a real network stack (S2 had *none*). WiFi STA joins at
boot, NTP provides a real clock/date, and **THINK now uploads the recorded WAV
and plays back the server's reply WAV** instead of the S2 fixed 1.5 s stub.
Requests run in a FreeRTOS task so a slow HTTP/TLS exchange never freezes LVGL,
the BOOT poll or the serial console. The pure, host-testable pieces are new
modules `uri` (request-target splitter) and `multipart` (upload-body layout).
The backend is still a placeholder: S6 swaps in the OpenAI-compatible AI API.

## Architecture diagram

```mermaid
flowchart LR
    subgraph Board["ESP32-S3 network module (S3)"]
        BTN["BOOT button"] --> PTT["push-to-talk poll"]
        PTT --> ST["state machine"]
        MIC["mic (I2S)"] --> REC["record WAV -> PSRAM (S2)"]
        REC --> THINK["THINK: multipart upload"]
        THINK --> JOB["async job task (core 0)"]
        JOB --> WIFI["WiFi STA"]
        WIFI <--> SRV["TLS HTTP client"]
        SRV[("LAN echo server / AI API")] -->|reply WAV| REP["reply buffer (PSRAM)"]
        REP --> PLAY["SPEAK: stream WAV -> I2S"]
        PLAY --> SPK["speaker"]
        WIFI --> NTP["NTP -> clock/date on TFT"]
        ST --> CLK["clock + batt + state + transcript UI"]
    end
```

## Sequence diagram (primary flow — network push-to-talk)

```mermaid
sequenceDiagram
    participant U as User
    participant B as Board
    participant S as Server (echo / AI)
    U->>B: hold BOOT
    B->>B: IDLE -> LISTEN, record 16k mono WAV into PSRAM
    U->>B: release BOOT
    B->>B: LISTEN -> THINK (LED amber)
    B->>S: POST multipart/form-data (file = speech.wav)
    S-->>B: reply WAV bytes (HTTP 200)
    B->>B: parse reply WAV -> replace g_wav
    B->>B: THINK -> SPEAK (LED red), stream reply to I2S
    B-->>U: spoken reply
    B->>B: SPEAK -> IDLE (LED green)
    Note over B: offline / no URL / timeout -> echo fallback (S2)
```

## Interface map / state machine

### State machine (unchanged transitions; THINK now network-driven)

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> LISTEN : BOOT press / record cmd
    LISTEN --> THINK : BOOT release / auto-stop
    THINK --> SPEAK : reply WAV ready (or echo fallback)
    SPEAK --> IDLE : playback done
    THINK --> IDLE : BOOT press (cancel)
    SPEAK --> IDLE : BOOT press (cancel)
```

### Interface map

| Signal / bus | Value / pin / format | Notes |
|---|---|---|
| Wi-Fi | 2.4 GHz STA, `Watashi-wa-WaiFai-desu` | L7 recipe; DHCP IP, reconnect while idle |
| NTP | `pool.ntp.org` + `time.nist.gov`; `TZ_OFFSET_SEC` (no DST) | real clock + day when synced; uptime fallback |
| HTTPS | `NetworkClientSecure.setInsecure()` (MVP) | S6/S7 tighten with a real CA |
| HTTP | `NetworkClient`; `HTTP_TIMEOUT_MS` 8000 (ms!) | core 3.3.x quirk from L7 |
| THINK upload | `POST <url>` multipart: `file` = `speech.wav`, `audio/wav` | body via `multipart` module |
| Reply cap | `MAX_RESP_BYTES` 512 KB PSRAM | GET cap `MAX_GET_BYTES` 8 KB |
| Worker task | 16 KB stack, core 0, prio 1 | one job at a time, `volatile` flags |
| Console | USB CDC @ 921600 | `wifi ip net http <u> ping post <u> record play vu audio` … |
## Design decisions
- **Async FreeRTOS job task** — a real HTTP/TLS round trip can take seconds; a
  blocking request would freeze LVGL/button/serial, undoing S2's "non-blocking
  pumps" rule. The loop snapshots the job into a heap struct, spawns a task, and
  polls two `volatile` flags; the task owns its allocations and cleans up after
  itself. One job at a time (`g_jobBusy` gate).
- **multipart WAV upload (not base64-JSON)** — audio STT endpoints commonly
  accept `multipart/form-data`; it also streams the WAV straight from PSRAM
  without a base64 blow-up. The pure `multipart` module computes exact byte
  layout and writes the fixed prefix/suffix (given a random boundary), so the
  glue only copies the PCM between them.
- **THINK = network, with the S2 echo stub as the offline fallback** — when no
  POST URL is configured, WiFi is down, or the job times out/errors, THINK plays
  the recording back (S2 behaviour) so the board stays fully usable offline and
  at boot. Keeps the devloop lightweight during hardware bring-up.
- **Reply replaces `g_wav`** — the server WAV (echo now; TTS later) becomes the
  SPEAK source, so `play` and the whole playback pump need no new code. S6/S7
  note: the reply must match the 16 kHz mono I2S config or be resampled, else it
  plays at the wrong speed.
- **NTP in S3 (was "NTP arrives with S3/WiFi" from S1)** — WiFi is a prerequisite
  for real time; a synced clock/date is a visible, verifiable win and de-risks
  the later transcript timestamps.
- **Pure modules follow dev rule §1.6** — `uri` (scheme/port/path split, TLS vs
  plain) and `multipart` (single-part upload layout + writers) are Arduino-free
  and host-tested; the network/OS work (WiFi, HTTPClient, tasks) stays in
  `src/main.cpp`.

## Build evidence
- `pio test -e native` → **58/58 PASS** (9 suites). New: `uri` (14 tests) and
  `multipart` (7 tests); `cli` extended for `wifi ip http ping post net`.
  The multipart suite caught two real bugs (see Issues).
- `pio run` → **SUCCESS** (espressif32 8.0.0 · Arduino core 3.3.12).
  RAM **56.5%** (185,060 / 327,680 B) · Flash **43.8%** (1,464,903 / 3,342,336 B);
  `firmware.bin` produced. (WiFi + HTTPClient + NetworkClientSecure + mbedTLS are
  now linked, so RAM/Flash grew from S2's 48.9% / 22.7%.)
- Echo server (`tools/echo_server.py`) smoke-tested locally: `GET /ping` →
  `pong`; `GET /tts.wav` → **200** RIFF; `POST /upload` with a real multipart
  body → **200, echoes the exact uploaded bytes** (round trip proven without the
  board).
- On-hardware verification **done 2026-11-23** (firmware already on the board
  from the S2→S3 reflash; PC LAN IP **192.168.1.14**, echo server via
  `python tools/echo_server.py`; captured with `tools/serial_capture.py`):
  - `ip` → WiFi connected `Watashi-wa-WaiFai-desu`, IP **192.168.1.16**,
    RSSI −53 dBm, gateway 192.168.1.1, **NTP synced**.
  - `http http://192.168.1.14:8000/tts.wav` → `[HTTP] reply 200 | 8192 B (wav)`
    (LAN GET through the async job task; body capped at the 8 KB GET limit).
  - `post http://192.168.1.14:8000/upload` → immediate test upload of the last
    take: `[NET] POST 167980 B WAV -> ...` → `[HTTP] reply 200 | 167980 B (wav)`
    — the server echoed the **exact** bytes back.
  - `record` → full network PTT: `LISTEN (cmd record)` → `record done -
    98348 bytes` → `THINK (network)...` → `[NET] server WAV 98348 B (3.07 s)
    -> SPEAK` → **2.99 s playback** → `IDLE (playback done)`; a `[BEAT] alive`
    logged mid-playback proves the loop stayed responsive during the HTTP
    exchange and playback. (No button was needed — the `record` command drives
    the same THINK/upload path as push-to-talk.)

## Issues & fixes
| Issue | Fix |
|---|---|
| multipart prefix/suffix writers were built with `sprintf`, which NUL-terminates | rewrote with `memcpy` so they emit **exactly** the layout byte counts (a NUL would overflow an exactly-sized body buffer and break binary slicing); caught by the full-body + "no trailing garbage" tests |
| multipart header validator rejected spaces | spaces are legal in quoted multipart filenames ("my recording.wav"); loosened to control/quote/CR/LF only — still blocks header injection; caught by the space-filename test |
| `cliParse` matched the whole line | now token-based (first whitespace-separated word) so `http <url>` / `post <url>` still resolve to their command |
| `Message.iter_parts()` is absent from Python 3.12's compat `BytesParser` (`AttributeError`) | `echo_server.py` now iterates `msg.walk()` and skips multipart containers |
| THINK must not freeze the board | L7's blocking GET was fine for a lab; S3 runs every request in the async worker task |
| 160 KB WAV must not go through `getString()` | reply bodies are streamed into a capped PSRAM buffer (`readReply`) instead of a `String` (free heap is only ~187 KB) |

## Acceptance
- [x] `uri` + `multipart` pure modules with Unity suites — `pio test -e native` **58/58 PASS**
- [x] `pio run` builds clean (RAM 56.5% / Flash 43.8%)
- [x] WiFi STA joins at boot; serial `wifi` retry + `ip`/`net` status
- [x] NTP + local clock/date on the TFT (uptime fallback when unsynced); `http`/`ping` GET over plain HTTP and HTTPS (`setInsecure`)
- [x] THINK uploads the recorded WAV (multipart) and SPEAK plays the server's reply; echo-fallback offline/error/timeout
- [x] Requests run in a FreeRTOS task (loop stays responsive — same principle as S2 pumps)
- [x] Serial: `wifi ip net http ping post` added alongside existing commands
- [x] LAN echo server tool (`tools/echo_server.py`) for on-hardware verification
- [x] Devlog follows the Track B template (Mermaid diagrams)
- [x] **On-hardware verified 2026-11-23** — WiFi + NTP live; LAN GET 200; multipart POST → exact-byte server echo → reply WAV → SPEAK → IDLE (serial evidence above)

## Next
- **S4 — UI shell (LVGL)**: status line + scrollable chat/transcript area using
  the transcript ring, driven by the network/STT text. See
  [`README.md`](README.md) stage index.