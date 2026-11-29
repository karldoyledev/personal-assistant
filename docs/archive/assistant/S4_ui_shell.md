# S4 — UI shell (LVGL: status header + scrollable chat)

## Goal
Turn the single S1–S3 status screen into a proper **UI shell**: a compact status
header (title, network/NTP, state, clock/date, battery) plus a **scrollable chat
panel** fed by the transcript ring. The single BOOT button grows a second job —
**tap = scroll the chat** (read older), **hold = push-to-talk** (unchanged audio
path). Pure chat-line role classification lives in a new host-tested `chat`
module. No network changes — S4 is presentation + input only.

## Architecture diagram

```mermaid
flowchart LR
    subgraph Board["ESP32-S3 UI shell (S4)"]
        BTN["BOOT button"] --> IN["input model: tap vs hold"]
        IN -->|"tap (short)"| SCROLL["scroll chat panel"]
        IN -->|"hold (>= 600 ms)"| PTT["push-to-talk (S2/S3 audio)"]
        RING["transcript ring (8 lines)"] --> CHAT["chat panel (LVGL)"]
        MOD["chat.h - role classify"] --> TINT["panel tint by role"]
        RING --> MOD
        NET["WiFi / NTP (S3)"] --> HDR["status header"]
        BAT["battery (S1)"] --> HDR
        ST["state machine (S1)"] --> HDR
        HDR --> SCR["320x240 TFT (L8 flush)"]
        CHAT --> SCR
    end
```

## Sequence diagram (primary flow — BOOT tap vs hold)

```mermaid
sequenceDiagram
    participant U as User
    participant B as Board
    U->>B: tap BOOT (short)
    B->>B: IDLE, press < 600 ms -> chatPageUp()
    B->>B: lv_obj_scroll_by(chat, -120 px) -> [UI] tap - chat scroll up
    U->>B: hold BOOT (>= 600 ms)
    B->>B: hold threshold crossed -> LISTEN (PTT hold)
    U->>B: speak, release
    B->>B: finish recording -> THINK -> SPEAK (echo / network reply)
    B->>B: new transcript line -> chat label + auto-scroll to bottom
```

## Interface map / state machine

### BOOT input model

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> IDLE : tap BOOT (scroll chat up)
    IDLE --> LISTEN : hold BOOT >= 600 ms (PTT)
    LISTEN --> THINK : BOOT release
    THINK --> SPEAK : reply WAV ready (or echo fallback)
    SPEAK --> IDLE : playback done
    THINK --> IDLE : BOOT press (cancel)
    SPEAK --> IDLE : BOOT press (cancel)
```

### Interface map

| Item | Value / pin / API | Notes |
|---|---|---|
| Display | ILI9341 320×240 rot 1, 16bpp | L8 flush; draw buf 320×40 |
| Status header | title · netSub · state · clock · day · batt | compact rows (y 4–58) |
| Chat panel | `lv_obj` scrollable (y 64, h 150) + wrapped `lv_label` | `LV_LABEL_LONG_WRAP`, `LV_DIR_VER` |
| Chat data | `Transcript` ring, capacity **8** (was 3) | 48-char lines; `chatClassify()` tints |
| BOOT tap | press < `PTT_HOLD_MS` 600 in IDLE | `chatPageUp()` → `lv_obj_scroll_by(…, -120)` |
| BOOT hold | press ≥ 600 ms in IDLE | deferred PTT: `beginListening("PTT hold")` |
| Auto-scroll | on every appended line | `lv_obj_scroll_to_y(obj, LV_COORD_MAX, …)` |
| Roles | `chat.h` `CHAT_ROLE_SYSTEM/USER/ASSISTANT` | tags `U:`/`A:`/`reply`/`server` → tint |

## Design decisions
- **BOOT dual-role via a hold threshold, not an LVGL indev** — the L8
  `LV_INDEV_TYPE_BUTTON` "clicks" focused widgets, which fights hold-to-talk. S4
  keeps the manual poll and defers PTT: a press in IDLE is *armed*; crossing
  `PTT_HOLD_MS` (600 ms) starts recording (`PTT hold`), a shorter release is a
  tap that scrolls the chat. THINK/SPEAK cancel on press is unchanged.
- **Chat = the transcript ring, scrollable** — no second conversation store. The
  ring capacity grew 3 → 8 lines so the panel has real content; each new line
  auto-scrolls to the bottom. Tap scrolls **up** (older messages) because the
  chat opens at the latest; that is the minimal, usable no-touch interaction.
- **Whole-panel role tint instead of per-line styling** — LVGL v8 has no
  trivial per-line color in a label; tinting the panel by the *latest* line's
  role (assistant green, user cyan, system grey) gives immediate feedback and
  keeps the code small.
- **`chat` pure module (dev rule §1.6)** — `chatClassify()` recognises the
  `U:`/`A:` tag convention (future S6 STT/LLM lines) and the current
  `reply`/`server` content; Arduino-free + host-tested, 6 tests.
- **Compact header frees screen for the chat** — the S1 48 px clock is gone from
  use (clock → 20 px in the header), shrinking Flash 43.8 % → 41.0 %.

## Build evidence
- `pio run` → **SUCCESS** (espressif32 8.0.0 · Arduino core 3.3.12).
- RAM **56.5%** (185,052 / 327,680 B) · Flash **41.0%** (1,368,831 / 3,342,336 B)
  — Flash *dropped* from S3's 43.8% because the 48 px clock font is no longer
  referenced (clock is now 20 px in the compact header).
- Host unit tests: `pio test -e native` → **64/64 PASS** (10 suites — new
  `chat` with 6 tests; all previous suites still green).
- On-hardware verification **done 2026-11-23** (download-mode flash on COM4 →
  power-cycle → console on COM5; captured via `tools/serial_capture.py`):
  - `info` → boot banner **`S4 UI shell | boot OK`**; Audio OK, WiFi
    `192.168.1.16`, NTP synced; Free heap 109,588 B, PSRAM 8,257,720 B.
  - `record` (3 s, offline echo fallback) filled the chat:
    `recording... speak now` → `record done - 98348 bytes` →
    `thinking (stub - no network)...` → `reply: echo of your recording (stub)`
    (classified ASSISTANT → green tint) → `playback done`.
  - **Tap ×3** → `[UI] tap - chat scroll up` (three times, user-pressed).
  - **Hold ≥ 600 ms** → `[LED] state = LISTEN (PTT hold)` → `released after
    3736 ms` → `record done - 102444 bytes` → `THINK (PTT release)` →
    `reply: echo of your recording (stub)` → `SPEAK (playback start)`.
  - (Chat panel visuals on the TFT confirmed by the user: header + panel layout.)

## Issues & fixes
| Issue | Fix |
|---|---|
| `lv_obj_scroll_to_bottom` is **v9** — not in LVGL v8.4 (compile error) | use the v8 idiom `lv_obj_scroll_to_y(obj, LV_COORD_MAX, LV_ANIM_ON)` which clamps to the bottom |
| `LV_VER_RES_MAX` not defined in this build | use `LV_COORD_MAX` (defined in `lv_area.h`) |
| First S4 build attempt errored on the scroll API | fixed, rebuilt; a concurrent interrupted run forced a full ~6 min framework rebuild (RAM/Flash unchanged) |
| A captured 22 s window missed the user's button presses | coordination-only; a longer live window then caught the taps and the full hold cycle |

## Acceptance
- [x] Builds clean (`pio run`, RAM 56.5% / Flash 41.0%)
- [x] Pure `chat` module (role classification) + Unity suite — `pio test -e native` **64/64 PASS**
- [x] Status header: title, network/NTP, state, clock/date, battery (compact rows)
- [x] Scrollable chat panel fed by the transcript ring (8 lines), auto-scroll to bottom on new lines
- [x] BOOT tap = scroll chat (serial `[UI] tap - chat scroll up`, 3× on hardware)
- [x] BOOT hold ≥ 600 ms = push-to-talk (serial `state = LISTEN (PTT hold)` → full cycle)
- [x] THINK/SPEAK cancel via BOOT unchanged
- [x] Chat tint by role (assistant green / user cyan / system grey)
- [x] Devlog follows the Track B template (Mermaid diagrams)

## Next
- **S5 — Assistant state machine**: formalise the IDLE/LISTEN/THINK/SPEAK machine
  (mostly already driving the UI/LED) with a pure, fully-tested module that owns
  the network job and playback coordination. See [`README.md`](README.md) stage
  index.
