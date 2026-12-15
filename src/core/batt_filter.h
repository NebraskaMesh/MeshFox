// Steady battery percentage for the status bar. The raw reading wobbles by a
// percent or two (57, 58, 57, ...); this keeps a one-minute average (one
// sample every 5 s) and only moves the shown value when the average has moved
// a whole percent away from it. Pure C++, tested natively.
#pragma once
#include <stdint.h>

namespace cm {

class BattFilter {
 public:
  static constexpr uint32_t kSampleMs = 5000;
  static constexpr int kSamples = 12;  // 12 x 5 s = 1 minute

  // Call often; takes a sample at most every kSampleMs. Returns the value to show.
  uint8_t feed(uint8_t pct, uint32_t now_ms) {
    if (pct > 100) pct = 100;
    if (count_ > 0 && now_ms - last_ms_ < kSampleMs) return shown_;
    last_ms_ = now_ms;
    samples_[head_] = pct;
    head_ = (head_ + 1) % kSamples;
    if (count_ < kSamples) count_++;
    uint32_t sum = 0;
    for (int i = 0; i < count_; i++) sum += samples_[i];
    const int avg10 = (int)(sum * 10 / (uint32_t)count_);  // tenths of a percent
    const int diff = avg10 - (int)shown_ * 10;
    if (!have_shown_ || diff >= 10 || diff <= -10) {
      shown_ = (uint8_t)((avg10 + 5) / 10);
      have_shown_ = true;
    }
    return shown_;
  }
  uint8_t shown() const { return shown_; }

 private:
  uint8_t samples_[kSamples] = {};
  int head_ = 0;
  int count_ = 0;
  uint32_t last_ms_ = 0;
  uint8_t shown_ = 0;
  bool have_shown_ = false;
};

}  // namespace cm
