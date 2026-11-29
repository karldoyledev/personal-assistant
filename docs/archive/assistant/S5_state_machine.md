# S5 — Assistant state machine (formal IDLE/LISTEN/THINK/SPEAK)

## Goal
Turn the hand-rolled S2/S3 flow (deadlines and the network-job/playback
coordination scattered across `main.cpp`) into a **formal, pure, fully-tested
state machine** that *owns* the assistant session: the state, **why** it is in
that state (a "phase" with an armed deadline), the tap-vs-hold input model,
session cancel, THINK network-vs-stub selection, all timeouts, and playback
completion. `main.cpp` becomes thin glue that only **executes** the machine's
actions (`SmEffect`) and feeds hardware facts back. No UI/audio/network feature
changes — S5 is structure + correctness.

## Architecture diagram

```mermaid
flowchart LR
    subgraph Board["ESP32-S3 (S5)"]
        BTN["BOOT button"] --> GLUE["main.cpp glue"]
        GLUE -->|"smPress/smRelease/smTick"| M["state_machine (pure)"]
        M -->|"SmEffect action"| GLUE
        GLUE -->|"BEGIN CAPTURE"| REC["I2S record (LISTEN)"]
        GLUE -->|"POST WAV / await"| NET["async net job (THINK)"]
        NET -->|"netOk / replied WAV"| GLUE
        GLUE -->|"stream audio"| PLAY["I2S playback (SPEAK)"]
        GLUE -->|"applyState"| LED["WS2812 + LVGL status"]
    end
    M -->|"phase + deadlines"| M
```

## Sequence diagram (primary flow — push-to-talk, hosted by the machine)

```mermaid
sequenceDiagram
    participant U as User
    participant G as Glue (main.cpp)
    participant M as StateMachine (pure)
    participant N as NetJob (async)
    U->>G: hold BOOT >= 600 ms
    G->>M: smTick -> EF_START_LISTEN
    M-->>G: state = LISTEN
    G->>G: beginCapture + LED (blue)
    U->>G: release BOOT
    G->>M: smRelease -> EF_RECORD_DONE
    G->>G: finalize WAV; netReady = fact
    G->>M: smRecordDone -> EF_THINK_NET
    M-->>G: state = THINK (phase think:net)
    G->>N: POST speech.wav (multipart)
    N-->>G: reply WAV
    G->>M: smNetResult(ok=true) -> EF_PLAYBACK_START
    M-->>G: state = SPEAK (phase speak:playing)
    G->>G: stream audio + LED (red) -> smPlaybackFinished -> EF_PLAYBACK_DONE
    M-->>G: state = IDLE
```

## Interface map / state machine

### Formal machine (states as phases — why / which deadline is armed)

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> IDLE : press BOOT (armed) -> short release (tap = scroll chat)
    IDLE --> LISTEN : hold >= 600 ms (PTT) | `record` cmd
    LISTEN --> THINK : release | auto-stop | max length
    THINK --> SPEAK : net result ok | net failed | timeout | stub timer done
    THINK --> IDLE : press (cancel)
    SPEAK --> IDLE : playback done | deadline safety-net | press (cancel)
```

The machine tracks state **plus** a `SmPhase` that explains *why* it is there and
what deadline is armed: `none`, `listen:autostop`, `think:net` (hard timeout),
`think:stub` (echo delay), `speak:playing` (playback deadline).

### Machine API (pure module, `src/state_machine.h/.cpp`)

| API | Returns / effect | Notes |
|---|---|---|
| `smInit(m, cfg, now)` | — | configure PTT/stub/timeout, state IDLE |
| `smPress(m, now)` | `EF_NONE` / `EF_CANCEL` | IDLE=arm, THINK/SPEAK=cancel, LISTEN=ignore |
| `smRelease(m, heldMs, now)` | `EF_CHAT_SCROLL_UP` / `EF_RECORD_DONE` / `EF_NONE` | tap vs PTT-release decide |
| `smStartRecordCmd(m, now, ms)` | `EF_START_LISTEN` | `record` cmd, arms auto-stop |
| `smRecordDone(m, now, wavOk)` | `EF_THINK_NET` / `EF_THINK_STUB` / `EF_NONE` | picks THINK mode from `m.netReady` |
| `smNetStartFailed(m, now)` | `EF_THINK_STUB` | job couldn't start → downgrade |
| `smNetResult(m, ok, now)` | `EF_PLAYBACK_START` / `EF_NONE` | stranded result ignored |
| `smTick(m, now)` | any effect | PTT threshold, autostop, stub/timeout/play dead-lines, SPEAK-without-audio guard |
| `smPlaybackStarted(m, durMs, now)` | — | arm SPEAK deadline |
| `smPlaybackFinished(m, now)` | `EF_PLAYBACK_DONE` | byte-progress end |
| `smManualPlay(m, now)` | `EF_THINK_STUB` | `play` cmd hop → echo |
| `smForceState(m, s, now)` | `EF_NONE` | debug `idle\|listen\|think\|speak` override |

Glue executes the returned `SmEffect` (`EF_START_LISTEN`, `EF_THINK_NET`,
`EF_PLAYBACK_START`, …) against the real audio/network/UI; the removed
hand-rolled `thinkPhase()`, `beginListening()`, `cancelSession()` and the
`thinkDoneAt/speakDoneAt/holdArmed/g_autoStopAt/g_thinkLive` statics are gone.

## Design decisions
- **Pure automaton owns decisions; glue owns side effects** (dev rule §1.6). The
  old flow mixed timers, the button model and the network logic into `main.cpp`
  with loose `static` deadlines. Now `state_machine` is a tiny, unit-tested
  driving machine: it holds the state + a `SmPhase` (why / which deadline is
  armed) and returns `SmEffect` actions the glue performs. Same
  "pure + host-tested, thin screwboard" boundary as `battery`/`button`/`cli`.
- **A result always beats the timeout** — `machineStep()` polls
  `smNetResult()` *before* `smTick()` (the old `thinkPhase()` ordering), so a
  WAV that arrives right at the deadline is played, not discarded.
- **Stranded results are discarded, not trusted** — `smNetResult()` only acts
  while the machine is in `PH_THINK_NET`; a reply that lands after a cancel or
  timeout returns `EF_NONE` and the glue frees it.

- **Force commands stay debug-only** — `idle|listen|think|speak` bypass the
  machine via `smForceState()` (no side effects) so interactive testing can
  still poke each state; real sessions always route through the automaton.
- **Timers collapsed into the machine** — the S2 stub delay, the S3 network
  deadline, the S4 `record` auto-stop and the S4 hold threshold are now one
  `SmConfig`, making every timeout decision trivially testable.

## Build evidence
- `pio test -e native` → **84/84 PASS** (state_machine suite grew **5 → 25**
  tests; all 9 other suites unchanged and green).
- `pio run` → **SUCCESS** (espressif32 8.0.0 · Arduino core 3.3.12).
  RAM **56.5%** (185,060 / 327,680 B) · Flash **41.0%** (1,370,019 / 3,342,336 B)
  — same as S4, Flash *slightly lower* (dead hand-rolled code removed).

## On-hardware verification (PlatformIO serial monitor, dev rule §1.6)
Flash then verify via the serial monitor (type commands; press BOOT / speak):
- `info` → boot banner **`S5 state machine | boot OK`**; `sm` → `state: IDLE,
  phase: none, deadline: 0`.
- **Tap BOOT** (short) → `[UI] tap - chat scroll up`, state stays IDLE.
- **Hold BOOT ≥ 600 ms, speak, release** → `state = LISTEN (PTT hold)` →
  `record done - N bytes` → `state = THINK (PTT release)` → (offline)
  `reply: echo of your recording (stub)` → `state = SPEAK (playback start)` →
  `playback done` → `state = IDLE`. LED blue → amber → red → green.
- **Cancel** during THINK/SPEAK (press again) → `state = IDLE (PTT cancel)`.
- **`record` (3 s)** → auto-stop fires the same THINK/SPEAK path.
- **`play`** → replays the last WAV via `think:stub -> echo`.
- Network offline → `thinking (stub - no network)...`; online with a post URL →
  `thinking (network)...` → server WAV / echo fallback.

## Issues & fixes
| Issue | Fix |
|---|---|
| Max-length recording previously called `finishRecording()` outside the machine | `pumpCapture` now routes it through `finishRecordingFromMachine("max length")` → same THINK path |
| A late network reply must not resurrect a cancelled session | `smNetResult()` returns `EF_NONE` unless `PH_THINK_NET`; glue discards |
| Timeout-vs-result race | `machineStep()` polls the result before `smTick()` |

## Acceptance
- [ ] Builds clean (`pio run`, RAM 56.5 % / Flash 41.0 %)
- [ ] **Pure `state_machine` module owns state + phase + all decisions** (network-job + playback coordination)
- [ ] Host suite covers tap/hold, cancel, THINK net/stub/fail/timeout, playback, auto-stop, force — `pio test -e native` **84/84 PASS**
- [ ] Hand-rolled `thinkPhase`/`beginListening`/`cancelSession` and loose timers removed from `main.cpp`
- [ ] On-hardware behaviour matches S4 (tap=scroll, hold=PTT, cancel, record/play) — **verify via serial monitor** (checklist above)
- [ ] Devlog follows Track B template (Mermaid state diagram)

## Next
- **S6 — AI backend integration**: point the S3/`PH_THINK_NET` upload at the
  OpenAI-compatible STT→LLM→TTS pipeline and render `U:`/`A:` text lines into
  the chat. See [`README.md`](README.md) stage index.