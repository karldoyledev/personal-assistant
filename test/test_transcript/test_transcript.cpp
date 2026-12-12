// Host unit tests for src/transcript.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include <string>
#include <new>
#include <vector>
#include "../canary.h"
#include <cstring>
#include "../../src/transcript.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_capacity_3(void) {
  Transcript t(3);
  TEST_ASSERT_EQUAL_UINT(0, t.count());
  TEST_ASSERT_EQUAL_STRING("", t.text());
}

void test_fill_and_roll(void) {
  Transcript t(3);
  t.push("a");
  t.push("b");
  t.push("c");
  TEST_ASSERT_EQUAL_UINT(3, t.count());
  TEST_ASSERT_EQUAL_STRING("a\nb\nc", t.text());
  t.push("d");
  TEST_ASSERT_EQUAL_UINT(3, t.count());
  TEST_ASSERT_EQUAL_STRING("b\nc\nd", t.text());
}

void test_capacity_clamped(void) {
  Transcript t(100);               // kMaxLines = 8
  for (int i = 0; i < 20; i++) t.push("x");
  TEST_ASSERT_EQUAL_UINT(8, t.count());
  TEST_ASSERT_EQUAL_STRING("x\nx\nx\nx\nx\nx\nx\nx", t.text());
}

void test_zero_capacity_becomes_one(void) {
  Transcript t(0);
  t.push("only");
  TEST_ASSERT_EQUAL_UINT(1, t.count());
  TEST_ASSERT_EQUAL_STRING("only", t.text());
}

void test_reset(void) {
  Transcript t(2);
  t.push("a");
  t.push("b");
  t.reset();
  TEST_ASSERT_EQUAL_UINT(0, t.count());
  TEST_ASSERT_EQUAL_STRING("", t.text());
}

void test_line_truncation(void) {
  Transcript t(1);
  char longLine[120];
  memset(longLine, 'q', sizeof(longLine) - 1);
  longLine[sizeof(longLine) - 1] = '\0';
  t.push(longLine);
  TEST_ASSERT_EQUAL_UINT(1, t.count());
  TEST_ASSERT_TRUE(strlen(t.text()) < sizeof(longLine));
}

// Canary (ROADMAP-hardening B3): the joined text is at its largest when every
// slot of the biggest ring holds a full line.
void test_canary_full_ring_join(void) {
  const std::string lng(Transcript::kLineLen * 2, 'x');
  for (unsigned cap = 0; cap <= Transcript::kMaxLines + 1; cap++) {
    CanaryBuf b(sizeof(Transcript));
    Transcript* t = new (b.bytes()) Transcript(cap);
    for (unsigned i = 0; i < Transcript::kMaxLines + 2; i++) t->push(lng.c_str());
    const unsigned n = t->count();
    TEST_ASSERT_EQUAL(n * (Transcript::kLineLen - 1) + (n - 1), strlen(t->text()));
    TEST_ASSERT_TRUE(b.intact());
  }
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_capacity_3);
  RUN_TEST(test_fill_and_roll);
  RUN_TEST(test_capacity_clamped);
  RUN_TEST(test_zero_capacity_becomes_one);
  RUN_TEST(test_reset);
  RUN_TEST(test_line_truncation);
  RUN_TEST(test_canary_full_ring_join);
  return UNITY_END();
}
