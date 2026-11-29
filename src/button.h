#pragma once
#include <cstdint>

// Debounced edge detector for the BOOT button (L3 pattern), extracted so the
// debounce logic is pure and host-testable. Feed the raw level plus a
// millis()-style clock; PRESS/RELEASE fire once a level change has been
// stable for the whole window (every transition is debounced).
class ButtonDebouncer {
public:
  enum Ev { EV_NONE, EV_PRESS, EV_RELEASE };

  explicit ButtonDebouncer(uint32_t debounceMs = 30);
  Ev update(bool pressed, uint32_t nowMs);   // pressed = button electrically down
  bool isDown() const;
private:
  uint32_t debounceMs_;
  bool lastRaw_;        // last sampled level
  bool confirmed_;      // level we last reported
  uint32_t changedAt_;  // millis() when the raw level last changed
};
