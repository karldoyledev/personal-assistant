#include "logbuf.h"
#include <cstdio>
#include <cstring>

LogBuf::LogBuf(unsigned capacity)
    : cap_(capacity == 0 ? 1 : (capacity > kMaxLines ? kMaxLines : capacity)),
      n_(0), write_(0) {
  reset();
}

void LogBuf::reset() {
  for (unsigned i = 0; i < kMaxLines; i++) lines_[i][0] = '\0';
  n_ = 0;
  write_ = 0;
}

void LogBuf::push(const char* line) {
  snprintf(lines_[write_ % cap_], kLineLen, "%s", line ? line : "");
  write_++;
  if (n_ < cap_) n_++;
}

unsigned LogBuf::count() const {
  return n_;
}

const char* LogBuf::line(unsigned i) const {
  if (i >= n_) return "";
  const unsigned start = (write_ + cap_ - n_) % cap_;
  return lines_[(start + i) % cap_];
}