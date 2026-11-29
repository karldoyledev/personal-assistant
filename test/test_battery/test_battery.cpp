// Host unit tests for src/battery.cpp (Unity, `pio test -e native`).
#include <unity.h>
#include "../../src/battery.cpp"

void setUp(void) {}
void tearDown(void) {}

void test_clamps(void) {
  TEST_ASSERT_EQUAL_INT(0, batteryPercent(2.9f));
  TEST_ASSERT_EQUAL_INT(0, batteryPercent(3.0f));
  TEST_ASSERT_EQUAL_INT(100, batteryPercent(4.2f));
  TEST_ASSERT_EQUAL_INT(100, batteryPercent(4.5f));
}

void test_midpoints(void) {
  TEST_ASSERT_EQUAL_INT(50, batteryPercent(3.6f));
  TEST_ASSERT_EQUAL_INT(25, batteryPercent(3.3f));
  TEST_ASSERT_EQUAL_INT(75, batteryPercent(3.9f));
}

void test_rounding(void) {
  TEST_ASSERT_EQUAL_INT(25, batteryPercent(3.3001f));   // just above 3.3 V
  TEST_ASSERT_EQUAL_INT(74, batteryPercent(3.89f));     // just below 3.9 V
}

int main(int argc, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_clamps);
  RUN_TEST(test_midpoints);
  RUN_TEST(test_rounding);
  return UNITY_END();
}
