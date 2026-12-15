// Unity tests for src/core/batt_filter.h.
#include <unity.h>
#include "core/batt_filter.h"

using cm::BattFilter;

void setUp(void) {}
void tearDown(void) {}

void test_first_reading_shows_at_once(void) {
  BattFilter f;
  TEST_ASSERT_EQUAL_UINT8(80, f.feed(80, 0));
}

void test_flicker_is_held_steady(void) {
  BattFilter f;
  uint32_t t = 0;
  uint8_t first = f.feed(58, t);
  for (int i = 0; i < 200; i++) {
    t += 1000;
    TEST_ASSERT_EQUAL_UINT8(first, f.feed((i & 1) ? 57 : 58, t));
  }
}

void test_real_drop_follows_within_a_minute(void) {
  BattFilter f;
  uint32_t t = 0;
  f.feed(60, t);
  for (int i = 0; i < 12; i++) f.feed(55, t += BattFilter::kSampleMs);
  TEST_ASSERT_EQUAL_UINT8(55, f.shown());
  // Charging back up is followed too.
  for (int i = 0; i < 12; i++) f.feed(90, t += BattFilter::kSampleMs);
  TEST_ASSERT_EQUAL_UINT8(90, f.shown());
}

void test_samples_are_rate_limited(void) {
  BattFilter f;
  f.feed(50, 0);
  for (int i = 0; i < 100; i++) f.feed(10, 100 + i);  // all within 5 s: ignored
  TEST_ASSERT_EQUAL_UINT8(50, f.shown());
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_first_reading_shows_at_once);
  RUN_TEST(test_flicker_is_held_steady);
  RUN_TEST(test_real_drop_follows_within_a_minute);
  RUN_TEST(test_samples_are_rate_limited);
  return UNITY_END();
}
