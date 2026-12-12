#pragma once
// Canary buffer for the FOUNDATION §1.6 boundary tests (checklist: test/README).
// Gives a writer exactly `cap` bytes between two guard zones and tells whether
// either guard was touched. Everything starts as 0xA5, the payload included, so
// a missing NUL terminator shows up too.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

struct CanaryBuf {
  static constexpr size_t  kGuard = 64;     // multiple of 16: keeps the payload aligned
  static constexpr uint8_t kFill  = 0xA5;

  explicit CanaryBuf(size_t cap) : cap_(cap), mem_(cap + 2 * kGuard, kFill) {}

  uint8_t*  bytes() { return mem_.data() + kGuard; }
  char*     chars() { return (char*)bytes(); }
  uint16_t* u16()   { return (uint16_t*)bytes(); }
  int16_t*  i16()   { return (int16_t*)bytes(); }
  size_t    cap() const { return cap_; }

  bool intact() const {
    for (size_t i = 0; i < kGuard; i++)
      if (mem_[i] != kFill || mem_[kGuard + cap_ + i] != kFill) return false;
    return true;
  }
  // True when a NUL lies inside the payload (the string is safe to read).
  bool terminated() { return cap_ > 0 && memchr(bytes(), 0, cap_) != nullptr; }

private:
  size_t cap_;
  std::vector<uint8_t> mem_;
};

// Calls write(char* out, size_t cap) -> bool for every cap in 0..need+4. The
// guards must survive each call, and the call must succeed exactly when
// cap >= need. Returns the first cap that broke the rule, or -1 if none did.
template <typename Fn>
static int canarySweep(size_t need, Fn write) {
  for (size_t cap = 0; cap <= need + 4; cap++) {
    CanaryBuf b(cap);
    const bool ok = write(b.chars(), cap);
    if (!b.intact() || ok != (cap >= need)) return (int)cap;
  }
  return -1;
}
