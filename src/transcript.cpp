#include "transcript.h"
#include <cstdio>
#include <cstring>

Transcript::Transcript(unsigned capacity)
    : cap_((capacity == 0) ? 1 : (capacity > kMaxLines ? kMaxLines : capacity)),
      n_(0) {
  reset();
}

void Transcript::reset() {
  for (unsigned i = 0; i < kMaxLines; i++) lines_[i][0] = '\0';
  n_ = 0;
}

void Transcript::push(const char* line) {
  for (unsigned i = 1; i < cap_; i++) memcpy(lines_[i - 1], lines_[i], kLineLen);
  snprintf(lines_[cap_ - 1], kLineLen, "%s", line ? line : "");
  if (n_ < cap_) n_++;
}

unsigned Transcript::count() const { return n_; }

const char* Transcript::text() {
  out_[0] = '\0';
  const unsigned start = cap_ - n_;
  for (unsigned i = start; i < cap_; i++) {
    strcat(out_, lines_[i]);
    if (i < cap_ - 1) strcat(out_, "\n");
  }
  return out_;
}
