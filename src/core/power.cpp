#include "core/power.h"

namespace cm::power {

void Manager::tick(uint32_t now_ms, uint32_t last_key_ms, bool gps_screen_open,
                   bool gps_fix_and_time_ok, bool new_message) {
  updateScreen(now_ms, last_key_ms, new_message);
  updateGps(now_ms, gps_screen_open, gps_fix_and_time_ok);
}

// Full for 30 s after the last key, then dim, then off after screen_off_min
// minutes (never off when that is 0). A new message lights the screen to dim
// for 10 s, but only when it was off.
void Manager::updateScreen(uint32_t now, uint32_t last_key, bool new_message) {
  bool msg_edge = new_message && !prev_new_message_;
  prev_new_message_ = new_message;
  if (msg_edge && brightness_ == ScreenOff) msg_wake_until_ = now + kScreenWakeMs;

  if ((int32_t)(now - last_key) < (int32_t)kScreenFullMs) {
    brightness_ = ScreenFull;
    return;
  }
  if (settings_.screen_off_min == 0) {
    brightness_ = ScreenDim;  // never off
    return;
  }
  uint32_t off_at = last_key + (uint32_t)settings_.screen_off_min * 60000u;
  if ((int32_t)(now - off_at) >= 0) {
    brightness_ = ((int32_t)(now - msg_wake_until_) < 0) ? ScreenDim : ScreenOff;
    return;
  }
  brightness_ = ScreenDim;
}

// Always on / Off follow the mode. Power save cycles on (up to 90 s, or 5 s
// earlier once the fix and time have been stable) and off (15 min). The GPS
// tab or radar keeps the module on; when it closes, an on phase that already
// used its 90 s ends at once. There is no wake command on the AT6668, so the
// caller only needs gpsOn(): the module wakes itself after its standby.
void Manager::updateGps(uint32_t now, bool gps_screen_open, bool gps_fix_and_time_ok) {
  if (settings_.gps_mode == GpsAlwaysOn) {
    gps_on_ = true;
    return;
  }
  if (settings_.gps_mode == GpsOff) {
    gps_on_ = false;
    return;
  }

  // Track a continuous fix with time for the early switch-off; a drop resets.
  if (gps_fix_and_time_ok) {
    if (!fix_ok_) {
      fix_ok_ = true;
      fix_ok_since_ = now;
    }
  } else {
    fix_ok_ = false;
  }

  if (gps_screen_open && !gps_on_) {
    // The GPS tab or radar was opened while the module slept: switch it on.
    gps_on_ = true;
    gps_phase_start_ = now;
    fix_ok_ = false;
  }

  if (!gps_on_) {
    // Sleeping: back on after the 15 min standby.
    if ((int32_t)(now - gps_phase_start_) >= (int32_t)kGpsOffMs) {
      gps_on_ = true;
      gps_phase_start_ = now;
      fix_ok_ = false;
    }
    return;
  }

  if (gps_screen_open) return;  // the screen keeps it on, whatever the clock says

  bool time_up = (int32_t)(now - gps_phase_start_) >= (int32_t)kGpsOnMs;
  bool fix_stable = fix_ok_ && (int32_t)(now - fix_ok_since_) >= (int32_t)kGpsFixEarlyMs;
  if (time_up || fix_stable) {
    gps_on_ = false;
    gps_phase_start_ = now;
  }
}

}  // namespace cm::power