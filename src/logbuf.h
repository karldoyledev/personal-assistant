#pragma once

// Ring of the most recent serial log lines — a "dmesg on the board". Pure,
// no Arduino dependencies, host-testable.
//
// logLine() in src/main.cpp pushes every [ms] [tag] msg line here; the `log`
// serial command dumps the ring newest-first. This makes a failure diagnosable
// even when nobody was watching the live serial monitor: reproduce, wait, then
// type `log` and paste the output.
class LogBuf {
public:
  static constexpr unsigned kMaxLines = 48;
  static constexpr unsigned kLineLen  = 96;

  explicit LogBuf(unsigned capacity = kMaxLines);
  void reset();             // clear all lines (count -> 0)
  void push(const char* line);   // append a snapshot; evicts the oldest when full
  unsigned count() const;   // lines currently held (0..capacity)
  const char* line(unsigned i) const;  // i in [0, count): oldest -> newest
private:
  char     lines_[kMaxLines][kLineLen];
  unsigned cap_;
  unsigned n_;             // held lines
  unsigned write_;         // total pushes (mod cap_ -> next slot)
};