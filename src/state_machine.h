#pragma once
#include <cstdint>

// Pure assistant state machine (L4 colours, S1) — grown in S5 into a formal
// driving automaton. No Arduino dependencies so this module is host-testable.
//
// What the machine OWNS (S5):
//   - the state (IDLE / LISTEN / THINK / SPEAK),
//   - WHY it is in a state — the "phase": which deadline is armed and what it
//     means (LISTEN auto-stop, THINK on an async network job vs a local echo
//     stub, SPEAK playback),
//   - every decision: tap-vs-hold input model, session cancel, THINK mode
//     selection (network vs stub), net-fail/no-start/timeout fallbacks,
//     playback completion.
// It returns *effects* (SmEffect) that the glue (src/main.cpp) must execute;
// audio streaming, HTTP jobs and LED/UI rendering stay in the glue. The glue
// feeds facts back: nowMs, whether a recording is usable, whether a network
// job started, its result, and playback progress.

enum AssistantState {
  ST_IDLE, ST_LISTEN, ST_THINK, ST_SPEAK, ST_COUNT
};

// Legacy transition-table event (L4 API, kept for compatibility).
enum SmEvent {
  EV_BTN_PRESS,    // push-to-talk: start recording / cancel
  EV_BTN_RELEASE,  // push-to-talk: stop recording
  EV_THINK_DONE,   // stub / API "thinking" finished
  EV_SPEAK_DONE    // stub / API "playback" finished
};

// S5: WHY the machine is in its current state (which mode/deadline is live).
enum SmPhase {
  PH_NONE = 0,            // no deadline armed
  PH_LISTEN_AUTOSTOP,     // LISTEN via the `record` command: auto-stop armed
  PH_THINK_NET,           // THINK: awaiting an async network job (deadline = timeout)
  PH_THINK_STUB,          // THINK: local echo timer (deadline = stub delay)
  PH_SPEAK_PLAYING        // SPEAK: playback deadline armed
};

// S5: actions the glue must perform after a machine call. One per call.
enum SmEffect {
  EF_NONE = 0,
  EF_CHAT_SCROLL_UP,    // BOOT released short while IDLE -> scroll the chat panel
  EF_START_LISTEN,      // PTT hold threshold crossed / `record` cmd -> begin capture
  EF_RECORD_DONE,       // LISTEN ended (release / auto-stop) -> finalize the WAV, then smRecordDone()
  EF_THINK_NET,         // enter THINK on a network job -> glue starts the upload
  EF_THINK_STUB,        // enter THINK on a local timer -> glue arms/uses the stub
  EF_PLAYBACK_START,    // THINK finished -> glue starts playback (server WAV or echo)
  EF_PLAYBACK_DONE,     // SPEAK finished -> glue logs it (machine is already IDLE)
  EF_CANCEL             // BOOT pressed in THINK/SPEAK -> glue cancels the session
};

struct SmConfig {
  uint32_t pttHoldMs;       // hold threshold for push-to-talk (S4: 600 ms)
  uint32_t thinkStubMs;     // local echo "thinking" gap (S2: 1500 ms)
  uint32_t thinkTimeoutMs;  // network THINK hard deadline (S6: 60000 = 3 hops * up to 30 s each)
};

// The machine instance. The glue owns one and only ever passes it + timestamps in.
struct SmMachine {
  AssistantState state;
  SmPhase        phase;
  uint32_t       deadline;    // armed while phase != PH_NONE
  uint32_t       pressAt;     // millis() when the current BOOT press began
  bool           pttArmed;    // press in IDLE: still a hold (PTT) or releases as a tap
  bool           netReady;    // glue-shown fact at THINK entry: a POST target + WiFi usable
  bool           netOk;       // last network job outcome (server WAV vs echo fallback)
  SmConfig       cfg;
};

const char* stateName(AssistantState s);
void stateRgb(AssistantState s, uint8_t& r, uint8_t& g, uint8_t& b);
AssistantState smNext(AssistantState s, SmEvent e);
const char* smPhaseName(SmPhase p);

void smInit(SmMachine& m, const SmConfig& cfg, uint32_t nowMs);

// BOOT press: arms a hold/PTT candidate in IDLE; cancels THINK/SPEAK; ignored in LISTEN.
SmEffect smPress(SmMachine& m, uint32_t nowMs);

// BOOT release after heldMs: a short release in IDLE scrolls the chat (tap); a
// release in LISTEN ends the recording (EF_RECORD_DONE).
SmEffect smRelease(SmMachine& m, uint32_t heldMs, uint32_t nowMs);

// `record` serial command: start a timed LISTEN (auto-stop after autoStopMs).
SmEffect smStartRecordCmd(SmMachine& m, uint32_t nowMs, uint32_t autoStopMs);

// LISTEN ended and the glue finalized the WAV (wavOk = usable recording). Enters
// THINK and picks network vs stub mode from m.netReady.
SmEffect smRecordDone(SmMachine& m, uint32_t nowMs, bool wavOk);

// Glue wanted a network job (EF_THINK_NET) but could not start one (busy/
// offline/alloc). Downgrades THINK to the local stub timer.
SmEffect smNetStartFailed(SmMachine& m, uint32_t nowMs);

// A network job finished while THINK-NET. netOk = HTTP success + a parseable WAV
// in the reply. A stranded result (machine not expecting it) -> EF_NONE.
SmEffect smNetResult(SmMachine& m, bool netOk, uint32_t nowMs);

// Per-loop time check: PTT hold threshold, LISTEN auto-stop, THINK stub/timeout
// deadlines, SPEAK deadline and the SPEAK-without-audio guard. Call every loop.
SmEffect smTick(SmMachine& m, uint32_t nowMs);

// Glue started real playback of durMs; arm the SPEAK playback deadline.
void smPlaybackStarted(SmMachine& m, uint32_t durMs, uint32_t nowMs);

// The audio pump finished feeding all bytes to I2S; end the SPEAK state.
SmEffect smPlaybackFinished(SmMachine& m, uint32_t nowMs);

// `play` serial command: hop THINK-stub with an immediate deadline, then echo.
SmEffect smManualPlay(SmMachine& m, uint32_t nowMs);

// Debug-only override (`idle|listen|think|speak` commands): force a state with
// no side effects. Returns EF_NONE; glue may immediately force another state.
SmEffect smForceState(SmMachine& m, AssistantState s, uint32_t nowMs);
