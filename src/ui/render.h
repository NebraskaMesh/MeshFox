#pragma once
// MeshFox renderer: draws one ui::App snapshot onto the shared 240x135
// canvas. Reads App getters only; no UI logic lives here. Colors come from
// the Theme in DisplaySettings; text_size picks Large (DejaVu) or Compact
// (6x8) layout.

#include <stdint.h>

#include <M5GFX.h>

#include "app.h"
#include "theme.h"

namespace cm {
namespace ui {

// Hardware status the renderer cannot get from App.
struct StatusInfo {
  int batt_pct;
  bool radio_ok;
  bool client_ready;
  uint32_t unread_total;
  uint32_t now_unix;  // device unix time for relative labels; 0 = clock unknown
  int32_t utc_offset_s = 0;  // local time = UTC + this (zone + DST)
  bool hour24 = true;        // false: 12-hour clock (1:05p)
  uint32_t now_ms = 0;       // millis(), drives the fox animations
  uint8_t charge = 0;        // ChargeDetector state: 0 battery, 1 charging, 2 USB, battery off
};

void renderApp(M5Canvas& c, const App& app, const StatusInfo& s, const DisplaySettings& ds);

// Start screen: the MeshFox logo and name, with a status line ("Starting
// radio...", "Ready", ...) under the tagline.
void renderSplash(M5Canvas& c, const DisplaySettings& ds, const char* status);

}  // namespace ui
}  // namespace cm