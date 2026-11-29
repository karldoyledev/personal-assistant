#pragma once

// Ring of the last N short text lines (S4 builds the chat area on this).
// Pure, no Arduino dependencies so this module is host-testable.
class Transcript {
public:
  static constexpr unsigned kMaxLines = 8;
  // Long replies (AI_REPLY_LEN) wrap in the chat label; the ring stores enough
  // per line that a real answer is actually readable instead of clipped to 47.
  static constexpr unsigned kLineLen  = 512;
  static constexpr unsigned kTextCap  = kMaxLines * kLineLen + 1;

  explicit Transcript(unsigned capacity = 3);
  void reset();
  void push(const char* line);
  unsigned count() const;
  const char* text();          // snapshot; valid until the next call
private:
  char     lines_[kMaxLines][kLineLen];
  char     out_[kTextCap];
  unsigned cap_;
  unsigned n_;
};
