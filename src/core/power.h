// Battery saving: screen brightness schedule and the GPS power-save cycle.
// Pure C++17 (no Arduino), tested natively. The wiring code (main.cpp) asks
// brightness() and gpsOn() after every tick and acts on the results.
#pragma once

#include <stdint.h>

namespace cm::power {

// GPS modes (stored in NVS as "gps_mode").
enum GpsMode : uint8_t {
  GpsAlwaysOn = 0,  // receiver never sleeps
  GpsPowerSave = 1, // on for up to 90 s, then off for 15 min, repeating
  GpsOff = 2,       // receiver stays off
};

// brightness() values.
enum ScreenLevel : uint8_t {
  ScreenOff = 0,
  ScreenDim = 1,
  ScreenFull = 2,
};

struct Settings {
  uint8_t gps_mode;       // GpsMode
  uint8_t screen_off_min; // 0 = never switch the screen off, else minutes
};

// Power save, screen off after 10 min (the defaults of the Setup rows).
inline Settings defaults() { return Settings{GpsPowerSave, 10}; }

class Manager {
 public:
  // Timing constants (ms); the tests use them so nothing is magic there.
  static constexpr uint32_t kScreenFullMs = 30000;      // full after the last key
  static constexpr uint32_t kScreenWakeMs = 10000;      // a new message wakes to dim
  static constexpr uint32_t kGpsOnMs = 90000;           // power save: on at most
  static constexpr uint32_t kGpsOffMs = 15 * 60 * 1000; // power save: off for
  static constexpr uint32_t kGpsFixEarlyMs = 5000;      // early off after a stable fix

  // Call once per loop. now_ms is millis(); last_key_ms is when the last key
  // was pressed (any value in the past); gps_screen_open is true while the GPS
  // tab or radar is open; gps_fix_and_time_ok is true while the parser has a
  // valid fix with a time; new_message is true on the tick a new message
  // arrived (only the false->true edge counts).
  void tick(uint32_t now_ms, uint32_t last_key_ms, bool gps_screen_open,
            bool gps_fix_and_time_ok, bool new_message);

  uint8_t brightness() const { return brightness_; }  // ScreenLevel
  bool gpsOn() const { return gps_on_; }

  void setSettings(const Settings& s) { settings_ = s; }
  const Settings& settings() const { return settings_; }

 private:
  void updateScreen(uint32_t now, uint32_t last_key, bool new_message);
  void updateGps(uint32_t now, bool gps_screen_open, bool gps_fix_and_time_ok);

  Settings settings_ = defaults();
  uint8_t brightness_ = ScreenFull;  // the screen is on at boot
  bool prev_new_message_ = false;
  uint32_t msg_wake_until_ = 0;      // message wake ends here (0 = none)

  bool gps_on_ = true;               // the module is on at boot
  uint32_t gps_phase_start_ = 0;     // when the current on/off phase began
  bool fix_ok_ = false;              // gps_fix_and_time_ok currently true
  uint32_t fix_ok_since_ = 0;        // ... since when (for the early off)
};

}  // namespace cm::power