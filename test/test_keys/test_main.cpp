// Unity tests for src/input/key_tracker (one event per key press).
#include <unity.h>
#include <initializer_list>
#include "input/key_tracker.h"

using cm::input::KeyTracker;

void setUp(void) {}
void tearDown(void) {}

static size_t step(KeyTracker& t, std::initializer_list<uint8_t> held, uint32_t ms, uint8_t* out) {
  uint8_t ids[12];
  size_t n = 0;
  for (uint8_t id : held) ids[n++] = id;
  return t.update(ids, n, ms, out, 8);
}

void test_rollover_types_each_key_once(void) {
  // The tester's bug: a down, b down (a still held), a up, b up -> "ab", not "abb".
  KeyTracker t;
  uint8_t out[8];
  TEST_ASSERT_EQUAL_UINT(1, step(t, {10}, 0, out));
  TEST_ASSERT_EQUAL_UINT8(10, out[0]);
  TEST_ASSERT_EQUAL_UINT(1, step(t, {10, 11}, 40, out));
  TEST_ASSERT_EQUAL_UINT8(11, out[0]);
  TEST_ASSERT_EQUAL_UINT(0, step(t, {11}, 80, out));
  TEST_ASSERT_EQUAL_UINT(0, step(t, {}, 120, out));
}

void test_bounce_is_ignored_but_real_repeat_types(void) {
  KeyTracker t;
  uint8_t out[8];
  step(t, {10}, 0, out);
  step(t, {}, 50, out);
  TEST_ASSERT_EQUAL_UINT(0, step(t, {10}, 60, out));   // back after 10 ms: bounce
  step(t, {}, 100, out);
  TEST_ASSERT_EQUAL_UINT(1, step(t, {10}, 200, out));  // "ll" typed on purpose
}

void test_held_key_does_not_repeat_and_order_is_kept(void) {
  KeyTracker t;
  uint8_t out[8];
  step(t, {10}, 0, out);
  for (uint32_t ms = 10; ms < 1000; ms += 10) TEST_ASSERT_EQUAL_UINT(0, step(t, {10}, ms, out));
  TEST_ASSERT_EQUAL_UINT(2, step(t, {10, 20, 21, 20}, 1000, out));  // duplicate id counted once
  TEST_ASSERT_EQUAL_UINT8(20, out[0]);
  TEST_ASSERT_EQUAL_UINT8(21, out[1]);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_rollover_types_each_key_once);
  RUN_TEST(test_bounce_is_ignored_but_real_repeat_types);
  RUN_TEST(test_held_key_does_not_repeat_and_order_is_kept);
  return UNITY_END();
}
