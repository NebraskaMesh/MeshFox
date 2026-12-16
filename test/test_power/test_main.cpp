// Unity tests for the pure C++ power manager (src/core/power). Timestamps
// only, no hardware: every rule is driven through tick() with made-up millis
// values. A small helper feeds a sequence of ticks with fixed inputs.
#include <unity.h>

#include "core/power.h"

using cm::power::Manager;
using cm::power::ScreenDim;
using cm::power::ScreenFull;
using cm::power::ScreenOff;

// ---------------------------------------------------------------------------
// Harness: one manager per test; feed() ticks with the given inputs and the
// defaults for the rest (no key since 0, no screen, no fix, no message).
// ---------------------------------------------------------------------------

static Manager g_pm;

void setUp(void) { g_pm = Manager(); }
void tearDown(void) {}

static void feed(uint32_t now, uint32_t last_key = 0, bool screen_open = false,
                 bool fix_ok = false, bool new_message = false) {
  g_pm.tick(now, last_key, screen_open, fix_ok, new_message);
}

// Power save with the screen off after 1 minute: a handy default for the
// screen tests that need the off point to come quickly.
static void powerSaveOff1min(void) {
  g_pm.setSettings(cm::power::Settings{cm::power::GpsPowerSave, 1});
}

// ---------------------------------------------------------------------------
// Defaults
// ---------------------------------------------------------------------------

void test_defaults(void) {
  cm::power::Settings s = cm::power::defaults();
  TEST_ASSERT_EQUAL_UINT8(cm::power::GpsPowerSave, s.gps_mode);
  TEST_ASSERT_EQUAL_UINT8(10, s.screen_off_min);
  TEST_ASSERT_EQUAL_UINT8(ScreenFull, g_pm.brightness());  // on at boot
  TEST_ASSERT_TRUE(g_pm.gpsOn());                          // module on at boot
}

// ---------------------------------------------------------------------------
// Screen: full for 30 s after the last key
// ---------------------------------------------------------------------------

void test_screen_full_for_30s_after_key(void) {
  feed(0, 0);
  TEST_ASSERT_EQUAL_UINT8(ScreenFull, g_pm.brightness());
  feed(29999, 0);
  TEST_ASSERT_EQUAL_UINT8(ScreenFull, g_pm.brightness());
}

void test_screen_dim_after_30s(void) {
  feed(29999, 0);
  feed(30000, 0);
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
}

void test_new_key_restores_full(void) {
  feed(100000, 0);  // long past full and dim (off_min default 10 -> not off yet)
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  feed(101000, 100000);
  TEST_ASSERT_EQUAL_UINT8(ScreenFull, g_pm.brightness());
}

// ---------------------------------------------------------------------------
// Screen: off after screen_off_min minutes, never when 0
// ---------------------------------------------------------------------------

void test_screen_off_after_minutes(void) {
  powerSaveOff1min();
  feed(59999, 0);
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  feed(60000, 0);
  TEST_ASSERT_EQUAL_UINT8(ScreenOff, g_pm.brightness());
}

void test_screen_never_off_when_zero(void) {
  g_pm.setSettings(cm::power::Settings{cm::power::GpsPowerSave, 0});
  feed(24 * 3600 * 1000u, 0);  // a day after the last key
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
}

// ---------------------------------------------------------------------------
// Screen: a new message wakes it to dim for 10 s, only when it was off
// ---------------------------------------------------------------------------

void test_message_wakes_off_screen_to_dim_10s(void) {
  powerSaveOff1min();
  feed(60000, 0);
  TEST_ASSERT_EQUAL_UINT8(ScreenOff, g_pm.brightness());
  feed(61000, 0, false, false, true);  // the message arrives
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  feed(70999, 0, false, false, false);
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  feed(71000, 0, false, false, false);  // 10 s after the message: off again
  TEST_ASSERT_EQUAL_UINT8(ScreenOff, g_pm.brightness());
}

void test_message_does_not_change_a_lit_screen(void) {
  powerSaveOff1min();
  feed(1000, 0);  // full (within 30 s of the key)
  feed(1000, 0, false, false, true);
  TEST_ASSERT_EQUAL_UINT8(ScreenFull, g_pm.brightness());
  feed(31000, 0);  // dim now
  feed(31000, 0, false, false, true);
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  feed(60000, 0, false, false, false);  // off
  feed(60000, 0, false, false, false);  // still off, no new message
  TEST_ASSERT_EQUAL_UINT8(ScreenOff, g_pm.brightness());
}

void test_message_edge_not_level(void) {
  // new_message held true must not extend the wake: it only counts on the
  // false->true edge.
  powerSaveOff1min();
  feed(60000, 0);
  TEST_ASSERT_EQUAL_UINT8(ScreenOff, g_pm.brightness());
  feed(61000, 0, false, false, true);   // edge: wake until 71000
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  for (uint32_t t = 62000; t <= 70000; t += 1000) feed(t, 0, false, false, true);
  feed(70999, 0, false, false, true);
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  feed(71000, 0, false, false, true);  // wake ended at 71000: off again
  TEST_ASSERT_EQUAL_UINT8(ScreenOff, g_pm.brightness());
}

void test_second_message_relights(void) {
  powerSaveOff1min();
  feed(60000, 0);
  feed(61000, 0, false, false, true);  // wake until 71000
  feed(72000, 0, false, false, false);
  TEST_ASSERT_EQUAL_UINT8(ScreenOff, g_pm.brightness());
  feed(73000, 0, false, false, true);  // another message: wake until 83000
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  feed(82999, 0, false, false, false);
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
}

void test_key_after_message_wake_wins(void) {
  powerSaveOff1min();
  feed(60000, 0);
  feed(61000, 0, false, false, true);  // dim wake
  feed(62000, 62000);                  // a key press: full for 30 s
  TEST_ASSERT_EQUAL_UINT8(ScreenFull, g_pm.brightness());
  feed(91999, 62000);
  TEST_ASSERT_EQUAL_UINT8(ScreenFull, g_pm.brightness());
  feed(92000, 62000);                  // past full; off point is at 122000 -> dim
  TEST_ASSERT_EQUAL_UINT8(ScreenDim, g_pm.brightness());
  feed(122000, 62000);                 // 1 min after the key, wake long gone -> off
  TEST_ASSERT_EQUAL_UINT8(ScreenOff, g_pm.brightness());
}

// ---------------------------------------------------------------------------
// GPS: Always on and Off modes
// ---------------------------------------------------------------------------

void test_gps_always_on(void) {
  g_pm.setSettings(cm::power::Settings{cm::power::GpsAlwaysOn, 10});
  feed(0);
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(3600 * 1000u);  // an hour later, screen closed, no fix
  TEST_ASSERT_TRUE(g_pm.gpsOn());
}

void test_gps_off_mode(void) {
  g_pm.setSettings(cm::power::Settings{cm::power::GpsOff, 10});
  feed(0);
  TEST_ASSERT_FALSE(g_pm.gpsOn());
  feed(1000, 0, true, true, false);  // even with the GPS tab open
  TEST_ASSERT_FALSE(g_pm.gpsOn());
}

// ---------------------------------------------------------------------------
// GPS: power save cycle (on up to 90 s, off 15 min, early off after 5 s of
// fix and time)
// ---------------------------------------------------------------------------

void test_gps_power_save_90s_cycle(void) {
  feed(0);
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(89999);
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(90000);  // 90 s up: off
  TEST_ASSERT_FALSE(g_pm.gpsOn());
  feed(90000 + Manager::kGpsOffMs - 1);
  TEST_ASSERT_FALSE(g_pm.gpsOn());
  feed(90000 + Manager::kGpsOffMs);  // 15 min after it went off: on again
  TEST_ASSERT_TRUE(g_pm.gpsOn());
}

void test_gps_early_off_after_5s_fix(void) {
  feed(0, 0, false, true);  // fix and time ok from the start
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(4999, 0, false, true);
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(5000, 0, false, true);  // 5 s of stable fix: off early
  TEST_ASSERT_FALSE(g_pm.gpsOn());
}

void test_gps_fix_drop_resets_early_timer(void) {
  feed(0, 0, false, true);
  feed(4000, 0, false, true);
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(5000, 0, false, false);  // fix lost: the 5 s restart
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(6000, 0, false, true);  // fix back at 6 s: off at 11 s
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(10999, 0, false, true);
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(11000, 0, false, true);
  TEST_ASSERT_FALSE(g_pm.gpsOn());
}

void test_gps_screen_open_keeps_it_on(void) {
  feed(0, 0, true);  // GPS tab open from boot
  feed(600 * 1000u, 0, true);  // 10 min later, still open: still on
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(601 * 1000u, 0, false);  // tab closed: the 90 s budget is long spent
  TEST_ASSERT_FALSE(g_pm.gpsOn());
}

void test_gps_screen_open_wakes_sleeping_module(void) {
  feed(0);
  feed(90000);  // off at 90 s
  TEST_ASSERT_FALSE(g_pm.gpsOn());
  feed(95000, 0, true);  // GPS tab opened while it slept
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(96000, 0, true);
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(180000, 0, false);  // closed 85 s after the wake: still within 90 s
  TEST_ASSERT_TRUE(g_pm.gpsOn());
  feed(185000, 0, false);  // 90 s after the wake: off
  TEST_ASSERT_FALSE(g_pm.gpsOn());
}

void test_gps_early_off_wakes_then_offs_again(void) {
  // After an early off, the cycle continues: on after the 15 min standby,
  // then a fresh 5 s of stable fix before the next early off.
  feed(0, 0, false, true);
  feed(5000, 0, false, true);
  TEST_ASSERT_FALSE(g_pm.gpsOn());  // early off
  feed(5000 + Manager::kGpsOffMs, 0, false, true);
  TEST_ASSERT_TRUE(g_pm.gpsOn());  // back on after the 15 min standby
  feed(5000 + Manager::kGpsOffMs + 5000, 0, false, true);
  TEST_ASSERT_TRUE(g_pm.gpsOn());  // fix timer restarted on wake: still on
  feed(5000 + Manager::kGpsOffMs + 10000, 0, false, true);
  TEST_ASSERT_FALSE(g_pm.gpsOn());  // and early off again 5 s later
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_defaults);
  RUN_TEST(test_screen_full_for_30s_after_key);
  RUN_TEST(test_screen_dim_after_30s);
  RUN_TEST(test_new_key_restores_full);
  RUN_TEST(test_screen_off_after_minutes);
  RUN_TEST(test_screen_never_off_when_zero);
  RUN_TEST(test_message_wakes_off_screen_to_dim_10s);
  RUN_TEST(test_message_does_not_change_a_lit_screen);
  RUN_TEST(test_message_edge_not_level);
  RUN_TEST(test_second_message_relights);
  RUN_TEST(test_key_after_message_wake_wins);
  RUN_TEST(test_gps_always_on);
  RUN_TEST(test_gps_off_mode);
  RUN_TEST(test_gps_power_save_90s_cycle);
  RUN_TEST(test_gps_early_off_after_5s_fix);
  RUN_TEST(test_gps_fix_drop_resets_early_timer);
  RUN_TEST(test_gps_screen_open_keeps_it_on);
  RUN_TEST(test_gps_screen_open_wakes_sleeping_module);
  RUN_TEST(test_gps_early_off_wakes_then_offs_again);
  return UNITY_END();
}