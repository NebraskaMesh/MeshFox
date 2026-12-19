// Works out whether the Cardputer-Adv is plugged in. Its hardware cannot report
// charging (M5Stack: "Cardputer and Cardputer-Adv cannot read battery charging
// status"), so this watches the battery voltage instead:
//  - plugging in makes the voltage jump up a few tens of mV within seconds,
//    unplugging makes it drop the same way (step rule);
//  - while charging it keeps rising, and on battery it never does (trend rule,
//    which also catches a Cardputer that started while already plugged in);
//  - with the battery switch off, the battery reads near zero while USB keeps
//    the Cardputer running (no-battery state).
// Thresholds come from a Cardputer-Adv with a full battery (the smallest case,
// the charger only trickles): 4146 mV unplugged, +28 mV plugging in, -26 mV
// unplugging. A lower battery charges harder and jumps more. Setup shows the
// live voltage and the biggest recent jump to check this. Pure C++, tested natively.
#pragma once
#include <stdint.h>

namespace cm {

class ChargeDetector {
 public:
  enum State : uint8_t { OnBattery = 0, Charging = 1, UsbNoBattery = 2 };

  static constexpr uint32_t kSampleMs = 1000;  // one reading a second
  static constexpr int kStepMv = 18;           // jump between ~2 s and ~7 s ago
  static constexpr int kTrendMin = 10;         // minutes compared by the trend rule
  static constexpr int kTrendUpMv = 20;        // rise over kTrendMin: charging
  static constexpr int kTrendDownMv = 20;      // fall over kTrendMin: not charging
  static constexpr int kNoBatteryMv = 3000;    // below this: battery switched off

  // Call often with the battery voltage; samples at most every kSampleMs.
  // Returns true when the state changed.
  bool feed(int mv, uint32_t now_ms) {
    if (sampled_ && now_ms - last_ms_ < kSampleMs) return false;
    sampled_ = true;
    last_ms_ = now_ms;
    const State before = state_;

    if (mv < kNoBatteryMv) {  // nothing to measure: running on USB alone
      state_ = UsbNoBattery;
      resetHistory(now_ms);
      return state_ != before;
    }
    if (state_ == UsbNoBattery) {  // battery switched back on while on USB
      state_ = Charging;
      resetHistory(now_ms);
      return true;
    }

    // Step rule on the last few seconds.
    recent_[head_] = (int16_t)mv;
    head_ = (head_ + 1) % kRecent;
    if (n_recent_ < kRecent) n_recent_++;
    if (n_recent_ == kRecent) {
      const int now3 = median3(at(0), at(1), at(2));
      const int then3 = median3(at(5), at(6), at(7));
      const int d = now3 - then3;
      steps_[step_head_] = (int16_t)d;
      step_head_ = (step_head_ + 1) % kSteps;
      if (d >= kStepMv || d <= -kStepMv) {
        state_ = d > 0 ? Charging : OnBattery;
        resetHistory(now_ms);
        return state_ != before;
      }
    }

    // Trend rule on one-minute averages.
    min_sum_ += mv;
    min_count_++;
    if (now_ms - min_start_ >= 60000u) {
      minutes_[min_head_] = (int16_t)(min_sum_ / min_count_);
      min_head_ = (min_head_ + 1) % (kTrendMin + 1);
      if (n_min_ < kTrendMin + 1) n_min_++;
      min_sum_ = 0;
      min_count_ = 0;
      min_start_ = now_ms;
      if (n_min_ == kTrendMin + 1) {
        const int newest = minutes_[(min_head_ + kTrendMin) % (kTrendMin + 1)];
        const int oldest = minutes_[min_head_];
        const int rise = newest - oldest;
        if (state_ != Charging && rise >= kTrendUpMv) state_ = Charging;
        else if (state_ == Charging && rise <= -kTrendDownMv) state_ = OnBattery;
      }
    }
    return state_ != before;
  }

  State state() const { return state_; }

  // MeshFox changed its own power draw (screen brightness, CPU speed): the
  // voltage shifts a little, so start the step comparison afresh.
  void loadChanged() {
    n_recent_ = 0;
    head_ = 0;
  }
  // Biggest voltage change (mV, signed) the step rule saw in the last 30 s;
  // shown in Setup so the thresholds can be checked on real hardware.
  int recentStep() const {
    int best = 0;
    for (int i = 0; i < kSteps; i++)
      if ((steps_[i] < 0 ? -steps_[i] : steps_[i]) > (best < 0 ? -best : best)) best = steps_[i];
    return best;
  }

 private:
  static constexpr int kRecent = 8;
  static constexpr int kSteps = 30;
  int16_t steps_[kSteps] = {};
  int step_head_ = 0;

  // i = 0 is the newest sample.
  int at(int i) const { return recent_[(head_ - 1 - i + 2 * kRecent) % kRecent]; }
  static int median3(int a, int b, int c) {
    if (a > b) { int t = a; a = b; b = t; }
    if (b > c) { int t = b; b = c; c = t; }
    return a > b ? a : b;
  }
  void resetHistory(uint32_t now_ms) {
    n_recent_ = 0;
    head_ = 0;
    n_min_ = 0;
    min_head_ = 0;
    min_sum_ = 0;
    min_count_ = 0;
    min_start_ = now_ms;
  }

  State state_ = OnBattery;
  bool sampled_ = false;
  uint32_t last_ms_ = 0;
  int16_t recent_[kRecent] = {};
  int head_ = 0;
  int n_recent_ = 0;
  int16_t minutes_[kTrendMin + 1] = {};
  int min_head_ = 0;
  int n_min_ = 0;
  int32_t min_sum_ = 0;
  int min_count_ = 0;
  uint32_t min_start_ = 0;
};

}  // namespace cm
