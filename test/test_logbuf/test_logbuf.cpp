// Host unit tests for src/logbuf.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include "../../src/logbuf.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_empty(void) {
  LogBuf b;
  TEST_ASSERT_EQUAL(0, b.count());
  TEST_ASSERT_EQUAL_STRING("", b.line(0));
}

void test_push_and_order(void) {
  LogBuf b;
  b.push("one");
  b.push("two");
  b.push("three");
  TEST_ASSERT_EQUAL(3, b.count());
  TEST_ASSERT_EQUAL_STRING("one", b.line(0));    // oldest
  TEST_ASSERT_EQUAL_STRING("two", b.line(1));
  TEST_ASSERT_EQUAL_STRING("three", b.line(2));  // newest
  TEST_ASSERT_EQUAL_STRING("", b.line(3));
}

void test_wraps_evicting_oldest(void) {
  LogBuf b(4);
  b.push("a");
  b.push("b");
  b.push("c");
  b.push("d");
  b.push("e");              // evicts "a"
  b.push("f");              // evicts "b"
  TEST_ASSERT_EQUAL(4, b.count());
  TEST_ASSERT_EQUAL_STRING("c", b.line(0));
  TEST_ASSERT_EQUAL_STRING("d", b.line(1));
  TEST_ASSERT_EQUAL_STRING("e", b.line(2));
  TEST_ASSERT_EQUAL_STRING("f", b.line(3));
}

void test_capacity_clamped(void) {
  LogBuf b(999);            // clamps to kMaxLines
  for (unsigned i = 0; i < 200; i++) {
    char m[64];
    snprintf(m, sizeof(m), "line-%u", i);
    b.push(m);
  }
  TEST_ASSERT_EQUAL(LogBuf::kMaxLines, b.count());
  // the oldest surviving line is the 200-kMaxLines-th
  char expect[64];
  snprintf(expect, sizeof(expect), "line-%u", 200 - LogBuf::kMaxLines);
  TEST_ASSERT_EQUAL_STRING(expect, b.line(0));
  TEST_ASSERT_EQUAL_STRING("line-199", b.line(LogBuf::kMaxLines - 1));
}

void test_zero_capacity_becomes_one(void) {
  LogBuf b(0);
  b.push("x");
  TEST_ASSERT_EQUAL(1, b.count());
  TEST_ASSERT_EQUAL_STRING("x", b.line(0));
}

void test_reset(void) {
  LogBuf b;
  b.push("one");
  b.reset();
  TEST_ASSERT_EQUAL(0, b.count());
  TEST_ASSERT_EQUAL_STRING("", b.line(0));
}

void test_line_truncation(void) {
  LogBuf b(2);
  char big[LogBuf::kLineLen + 30];
  for (size_t i = 0; i < sizeof(big) - 2; i++) big[i] = 'x';
  big[sizeof(big) - 2] = '\0';
  b.push(big);
  TEST_ASSERT_EQUAL(LogBuf::kLineLen - 1, strlen(b.line(0)));
}

// Canary (ROADMAP-hardening B3): oversized lines through several wraps must stay
// in their own slot and inside the object.
void test_canary_oversized_lines(void) {
  const std::string lng(LogBuf::kLineLen * 3, 'x');
  for (unsigned cap = 0; cap <= LogBuf::kMaxLines + 1; cap++) {
    CanaryBuf b(sizeof(LogBuf));
    LogBuf* lb = new (b.bytes()) LogBuf(cap);
    for (unsigned i = 0; i < LogBuf::kMaxLines * 2 + 1; i++) lb->push(lng.c_str());
    TEST_ASSERT_TRUE(b.intact());
    for (unsigned i = 0; i < lb->count(); i++)
      TEST_ASSERT_EQUAL(LogBuf::kLineLen - 1, strlen(lb->line(i)));
  }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_empty);
  RUN_TEST(test_push_and_order);
  RUN_TEST(test_wraps_evicting_oldest);
  RUN_TEST(test_capacity_clamped);
  RUN_TEST(test_zero_capacity_becomes_one);
  RUN_TEST(test_reset);
  RUN_TEST(test_line_truncation);
  RUN_TEST(test_canary_oversized_lines);
  return UNITY_END();
}