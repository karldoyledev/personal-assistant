// Host unit tests for src/button.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include "../../src/button.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_press_and_release(void) {
  ButtonDebouncer b(30);
  uint32_t now = 0;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(true, now));    // raw edge -> window starts
  now = 29;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(true, now));    // still inside window
  now = 30;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_PRESS, b.update(true, now));
  TEST_ASSERT_TRUE(b.isDown());
  now = 200;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(false, now));   // raw edge -> window starts
  now = 229;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(false, now));   // still inside window
  now = 230;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_RELEASE, b.update(false, now));
  TEST_ASSERT_FALSE(b.isDown());
}

void test_release_bounce_is_filtered(void) {
  ButtonDebouncer b(30);
  uint32_t now = 40;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(true, now));    // raw edge -> window starts
  now = 70;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_PRESS, b.update(true, now));   // confirmed press
  now = 71;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(false, now));   // release bounce starts
  now = 80;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(true, now));    // bounced back < window
  now = 200;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(false, now));   // real release, window starts
  now = 230;
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_RELEASE, b.update(false, now));
  TEST_ASSERT_FALSE(b.isDown());
}

void test_fast_debounce_press(void) {
  ButtonDebouncer b(1);
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(true, 5));      // edge
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_PRESS, b.update(true, 6));     // stable 1 ms
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(false, 7));     // edge
  TEST_ASSERT_EQUAL(ButtonDebouncer::EV_RELEASE, b.update(false, 8));
}

void test_rapid_bounce_is_filtered(void) {
  ButtonDebouncer b(10);
  uint32_t now = 0;
  for (int i = 0; i < 50; i++) {          // level toggles every 2 ms << window
    now += 2;
    ButtonDebouncer::Ev ev = b.update((i % 2) == 0, now);
    TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, ev);
  }
  TEST_ASSERT_FALSE(b.isDown());
}

void test_stable_level_emits_nothing(void) {
  ButtonDebouncer b(30);
  for (uint32_t now = 0; now < 100; now++) {
    TEST_ASSERT_EQUAL(ButtonDebouncer::EV_NONE, b.update(false, now));
  }
  TEST_ASSERT_FALSE(b.isDown());
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_press_and_release);
  RUN_TEST(test_release_bounce_is_filtered);
  RUN_TEST(test_fast_debounce_press);
  RUN_TEST(test_rapid_bounce_is_filtered);
  RUN_TEST(test_stable_level_emits_nothing);
  return UNITY_END();
}

