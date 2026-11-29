#include "button.h"

ButtonDebouncer::ButtonDebouncer(uint32_t debounceMs)
    : debounceMs_(debounceMs ? debounceMs : 1),
      lastRaw_(false), confirmed_(false), changedAt_(0) {}

bool ButtonDebouncer::isDown() const { return confirmed_; }

ButtonDebouncer::Ev ButtonDebouncer::update(bool pressed, uint32_t nowMs) {
  if (pressed != lastRaw_) {            // raw edge: start a fresh window
    lastRaw_ = pressed;
    changedAt_ = nowMs;
    return EV_NONE;
  }
  if (pressed == confirmed_) return EV_NONE;              // already reported
  if (nowMs - changedAt_ < debounceMs_) return EV_NONE;   // bounce: not stable yet
  confirmed_ = pressed;                 // level stable past the window
  return confirmed_ ? EV_PRESS : EV_RELEASE;
}
