#include "state_machine.h"

static const char* const kNames[ST_COUNT] = { "IDLE", "LISTEN", "THINK", "SPEAK" };
static const uint8_t kRgb[ST_COUNT][3] = {
  { 0, 255, 0 },     // IDLE   = green
  { 0, 0, 255 },     // LISTEN = blue
  { 255, 180, 0 },   // THINK  = amber
  { 255, 0, 0 },     // SPEAK  = red
};
static const char* const kPhaseNames[] = {
  "none", "listen:autostop", "think:net", "think:stub", "speak:playing"
};

const char* stateName(AssistantState s) {
  return (s >= ST_IDLE && s < ST_COUNT) ? kNames[s] : "?";
}

void stateRgb(AssistantState s, uint8_t& r, uint8_t& g, uint8_t& b) {
  if (s < ST_IDLE || s >= ST_COUNT) { r = g = b = 0; return; }
  r = kRgb[s][0]; g = kRgb[s][1]; b = kRgb[s][2];
}

AssistantState smNext(AssistantState s, SmEvent e) {
  switch (s) {
    case ST_IDLE:   return (e == EV_BTN_PRESS)   ? ST_LISTEN : s;
    case ST_LISTEN: return (e == EV_BTN_RELEASE) ? ST_THINK  : s;
    case ST_THINK:  return (e == EV_THINK_DONE)  ? ST_SPEAK  :
                           (e == EV_BTN_PRESS)   ? ST_IDLE   : s;   // cancel
    case ST_SPEAK:  return (e == EV_SPEAK_DONE || e == EV_BTN_PRESS) ? ST_IDLE : s;
    default:        return s;
  }
}

const char* smPhaseName(SmPhase p) {
  const int n = (int)(sizeof(kPhaseNames) / sizeof(kPhaseNames[0]));
  return (p >= PH_NONE && (int)p < n) ? kPhaseNames[p] : "?";
}

void smInit(SmMachine& m, const SmConfig& cfg, uint32_t nowMs) {
  m.cfg      = cfg;
  m.state    = ST_IDLE;
  m.phase    = PH_NONE;
  m.deadline = 0;
  m.pressAt  = nowMs;
  m.pttArmed = false;
  m.netReady = false;
  m.netOk    = false;
}

SmEffect smPress(SmMachine& m, uint32_t nowMs) {
  switch (m.state) {
    case ST_IDLE:                 // arm a hold/PTT candidate; a short release = tap
      m.pressAt  = nowMs;
      m.pttArmed = true;
      return EF_NONE;
    case ST_LISTEN:               // already recording - keep pumping
      return EF_NONE;
    case ST_THINK:
    case ST_SPEAK:                // cancel the session
      m.state    = ST_IDLE;
      m.phase    = PH_NONE;
      m.deadline = 0;
      m.pttArmed = false;
      return EF_CANCEL;
    default:
      return EF_NONE;
  }
}

SmEffect smRelease(SmMachine& m, uint32_t heldMs, uint32_t nowMs) {
  if (m.state == ST_LISTEN) {
    // PTT release: the recording ends. The machine stays in LISTEN until the
    // glue finalizes the WAV and calls smRecordDone() (EF_THINK_*).
    return EF_RECORD_DONE;
  }
  if (m.state == ST_IDLE && m.pttArmed) {
    m.pttArmed = false;
    // A hold that crossed the threshold already moved to LISTEN in a tick; only
    // a genuinely short release is a tap. (heldMs here is a rare race fallback
    // because the glue ticks between press and release.)
    return (heldMs < m.cfg.pttHoldMs) ? EF_CHAT_SCROLL_UP : EF_NONE;
  }
  return EF_NONE;
}

SmEffect smStartRecordCmd(SmMachine& m, uint32_t nowMs, uint32_t autoStopMs) {
  m.state    = ST_LISTEN;
  m.phase    = PH_LISTEN_AUTOSTOP;
  m.deadline = autoStopMs ? nowMs + autoStopMs : 0;
  m.pttArmed = false;
  return EF_START_LISTEN;
}

SmEffect smRecordDone(SmMachine& m, uint32_t nowMs, bool wavOk) {
  if (!wavOk || m.state != ST_LISTEN) {       // too short / unexpected stop
    m.state    = ST_IDLE;
    m.phase    = PH_NONE;
    m.deadline = 0;
    m.pttArmed = false;
    return EF_NONE;
  }
  m.state = ST_THINK;
  if (m.netReady) {                           // POST the WAV, wait for the reply
    m.phase    = PH_THINK_NET;
    m.deadline = nowMs + m.cfg.thinkTimeoutMs;
    return EF_THINK_NET;
  }
  m.phase    = PH_THINK_STUB;                 // offline echo timer
  m.deadline = nowMs + m.cfg.thinkStubMs;
  return EF_THINK_STUB;
}

SmEffect smNetStartFailed(SmMachine& m, uint32_t nowMs) {
  if (m.state != ST_THINK || m.phase != PH_THINK_NET) return EF_NONE;
  m.phase    = PH_THINK_STUB;
  m.deadline = nowMs + m.cfg.thinkStubMs;
  return EF_THINK_STUB;
}

SmEffect smNetResult(SmMachine& m, bool netOk, uint32_t nowMs) {
  if (m.state != ST_THINK || m.phase != PH_THINK_NET) return EF_NONE;  // stranded result
  m.phase    = PH_NONE;
  m.deadline = 0;
  m.netOk    = netOk;
  m.state    = ST_SPEAK;   // glue picks the WAV (server or echo), then smPlaybackStarted()
  return EF_PLAYBACK_START;
}

SmEffect smTick(SmMachine& m, uint32_t nowMs) {
  // PTT hold threshold crossed -> begin listening (deferred push-to-talk).
  if (m.state == ST_IDLE && m.pttArmed &&
      nowMs - m.pressAt >= m.cfg.pttHoldMs) {
    m.pttArmed = false;
    m.state    = ST_LISTEN;
    m.phase    = PH_NONE;
    m.deadline = 0;
    return EF_START_LISTEN;
  }
  // `record` command auto-stop.
  if (m.state == ST_LISTEN && m.phase == PH_LISTEN_AUTOSTOP &&
      m.deadline != 0 && nowMs >= m.deadline) {
    m.phase    = PH_NONE;
    m.deadline = 0;
    return EF_RECORD_DONE;
  }
  if (m.state != ST_THINK && m.state != ST_SPEAK) return EF_NONE;

  // THINK on a network job: only the hard deadline is time-driven here; the
  // result itself arrives via smNetResult() from the glue.
  if (m.state == ST_THINK && m.phase == PH_THINK_NET) {
    if (nowMs >= m.deadline) {                 // timeout -> echo fallback
      m.phase    = PH_NONE;
      m.deadline = 0;
      m.netOk    = false;
      m.state    = ST_SPEAK;
      return EF_PLAYBACK_START;
    }
    return EF_NONE;
  }
  if (m.state == ST_THINK && m.phase == PH_THINK_STUB) {
    if (nowMs >= m.deadline) {                 // local echo timer done
      m.phase    = PH_NONE;
      m.deadline = 0;
      m.netOk    = false;
      m.state    = ST_SPEAK;
      return EF_PLAYBACK_START;
    }
    return EF_NONE;
  }
  // SPEAK: safety-net playback deadline + the forced-SPEAK-without-audio guard.
  if (m.state == ST_SPEAK) {
    if (m.phase == PH_SPEAK_PLAYING && nowMs >= m.deadline) {
      m.state    = ST_IDLE;
      m.phase    = PH_NONE;
      m.deadline = 0;
      return EF_PLAYBACK_DONE;                 // deadline force-completes playback
    }
    if (m.phase == PH_NONE) {
      m.state = ST_IDLE;                       // `speak` debug command, no audio
      return EF_NONE;
    }
  }
  return EF_NONE;
}

void smPlaybackStarted(SmMachine& m, uint32_t durMs, uint32_t nowMs) {
  m.state    = ST_SPEAK;
  m.phase    = PH_SPEAK_PLAYING;
  m.deadline = nowMs + durMs;
  m.pttArmed = false;
}

SmEffect smPlaybackFinished(SmMachine& m, uint32_t nowMs) {
  if (m.state != ST_SPEAK) return EF_NONE;
  m.state    = ST_IDLE;
  m.phase    = PH_NONE;
  m.deadline = 0;
  return EF_PLAYBACK_DONE;
}

SmEffect smManualPlay(SmMachine& m, uint32_t nowMs) {
  m.state    = ST_THINK;
  m.phase    = PH_THINK_STUB;
  m.deadline = nowMs;                          // next tick -> EF_PLAYBACK_START (echo)
  m.pttArmed = false;
  return EF_THINK_STUB;
}

SmEffect smForceState(SmMachine& m, AssistantState s, uint32_t nowMs) {
  m.state    = (s >= ST_IDLE && s < ST_COUNT) ? s : ST_IDLE;
  m.phase    = PH_NONE;
  m.deadline = 0;
  m.pttArmed = false;
  m.pressAt  = nowMs;
  return EF_NONE;
}
