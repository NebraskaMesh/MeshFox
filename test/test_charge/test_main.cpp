// Tests for ChargeDetector (core/charge_detect.h): plug-in from the battery voltage.
#include <unity.h>

#include "core/charge_detect.h"

using cm::ChargeDetector;

void setUp(void) {}
void tearDown(void) {}

// Feeds `secs` one-second samples of `mv` starting at *t; returns the last state.
static ChargeDetector::State run(ChargeDetector& d, uint32_t* t, int secs, int mv) {
  for (int i = 0; i < secs; i++, *t += 1000) d.feed(mv, *t);
  return d.state();
}

void test_starts_on_battery_and_stays_on_steady_voltage(void) {
  ChargeDetector d;
  uint32_t t = 0;
  TEST_ASSERT_EQUAL(ChargeDetector::OnBattery, run(d, &t, 900, 3900));
}

void test_own_load_change_is_not_a_plug(void) {
  ChargeDetector d;
  uint32_t t = 0;
  run(d, &t, 20, 4000);
  d.loadChanged();  // the screen turned off: the voltage rises a little
  TEST_ASSERT_EQUAL(ChargeDetector::OnBattery, run(d, &t, 20, 4020));
}

void test_full_battery_small_steps(void) {
  // Measured on a full Cardputer-Adv: 4146 mV, +28 plugging in, -26 unplugging.
  ChargeDetector d;
  uint32_t t = 0;
  run(d, &t, 20, 4146);
  TEST_ASSERT_EQUAL(ChargeDetector::Charging, run(d, &t, 10, 4174));
  TEST_ASSERT_EQUAL(ChargeDetector::Charging, run(d, &t, 120, 4170));
  TEST_ASSERT_EQUAL(ChargeDetector::OnBattery, run(d, &t, 10, 4144));
}

void test_plug_and_unplug_steps(void) {
  ChargeDetector d;
  uint32_t t = 0;
  run(d, &t, 20, 3900);
  TEST_ASSERT_EQUAL(ChargeDetector::Charging, run(d, &t, 10, 3990));   // +90 mV step
  TEST_ASSERT_EQUAL_INT(90, d.recentStep());
  TEST_ASSERT_EQUAL(ChargeDetector::Charging, run(d, &t, 60, 4000));
  TEST_ASSERT_EQUAL(ChargeDetector::OnBattery, run(d, &t, 10, 3920));  // -80 mV step
}

void test_noise_does_not_trigger(void) {
  ChargeDetector d;
  uint32_t t = 0;
  for (int i = 0; i < 600; i++, t += 1000) d.feed(3900 + ((i * 37) % 17) - 8, t);  // +-8 mV
  TEST_ASSERT_EQUAL(ChargeDetector::OnBattery, d.state());
  // A single spike is ignored by the median.
  d.feed(4100, t);
  t += 1000;
  TEST_ASSERT_EQUAL(ChargeDetector::OnBattery, run(d, &t, 10, 3900));
}

void test_slow_rise_means_charging_slow_fall_ends_it(void) {
  ChargeDetector d;
  uint32_t t = 0;
  // Started while plugged in: no step, but the voltage climbs ~4 mV a minute.
  int mv = 3800;
  for (int i = 0; i < 12 * 60; i++, t += 1000) {
    if (i % 15 == 0) mv++;
    d.feed(mv, t);
  }
  TEST_ASSERT_EQUAL(ChargeDetector::Charging, d.state());
  // Then it falls slowly (unplug missed): back on battery within ~10 minutes.
  for (int i = 0; i < 12 * 60; i++, t += 1000) {
    if (i % 20 == 0) mv--;
    d.feed(mv, t);
  }
  TEST_ASSERT_EQUAL(ChargeDetector::OnBattery, d.state());
}

void test_battery_switch_off_and_on(void) {
  ChargeDetector d;
  uint32_t t = 0;
  run(d, &t, 5, 3900);
  TEST_ASSERT_TRUE(d.feed(0, t));
  TEST_ASSERT_EQUAL(ChargeDetector::UsbNoBattery, d.state());
  t += 1000;
  TEST_ASSERT_TRUE(d.feed(4050, t));  // switch back on while on USB: charging
  TEST_ASSERT_EQUAL(ChargeDetector::Charging, d.state());
}

void test_samples_once_a_second(void) {
  ChargeDetector d;
  TEST_ASSERT_FALSE(d.feed(3900, 0));
  for (uint32_t ms = 10; ms < 1000; ms += 10) TEST_ASSERT_FALSE(d.feed(0, ms));  // ignored
  TEST_ASSERT_EQUAL(ChargeDetector::OnBattery, d.state());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_starts_on_battery_and_stays_on_steady_voltage);
  RUN_TEST(test_full_battery_small_steps);
  RUN_TEST(test_own_load_change_is_not_a_plug);
  RUN_TEST(test_plug_and_unplug_steps);
  RUN_TEST(test_noise_does_not_trigger);
  RUN_TEST(test_slow_rise_means_charging_slow_fall_ends_it);
  RUN_TEST(test_battery_switch_off_and_on);
  RUN_TEST(test_samples_once_a_second);
  return UNITY_END();
}
