#pragma once
// CardMesh theme and display settings. Pure C++17: no Arduino, no drawing.
// Colors are RGB565 (the M5GFX/ST7789 pixel format). An editor walks every
// color by index with roleName()/role(); an editor palette and a persistent
// DisplaySettings blob (serialize/deserialize) round out the model.

#include <stddef.h>
#include <stdint.h>

namespace cm {
namespace ui {

// Pack 8-bit-per-channel RGB into RGB565.
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Every color role in one Theme, in order. The 6 sender colors are roles
// kRoleSender0..kRoleSender5, so roleCount() is 25.
enum Role : int {
  kRoleBg = 0,
  kRoleText,
  kRoleTextDim,
  kRoleBarBg,
  kRoleBarText,
  kRoleTabBg,
  kRoleTabOnBg,
  kRoleTabOnText,
  kRoleSelBg,
  kRoleSelText,
  kRoleSelDim,
  kRoleBadgeBg,
  kRoleBadgeText,
  kRoleAccent,
  kRoleOk,
  kRoleWarn,
  kRoleErr,
  kRoleBubbleIn,
  kRoleBubbleOut,
  kRoleSender0 = 19,
  kRoleSender1,
  kRoleSender2,
  kRoleSender3,
  kRoleSender4,
  kRoleSender5,
  kRoleCount = 25
};

constexpr int roleCount() { return kRoleCount; }

// One full color set. name is for the editor UI only (max 15 chars + NUL).
struct Theme {
  char name[16];
  uint16_t bg;
  uint16_t text;
  uint16_t text_dim;
  uint16_t bar_bg;
  uint16_t bar_text;
  uint16_t tab_bg;
  uint16_t tab_on_bg;
  uint16_t tab_on_text;
  uint16_t sel_bg;
  uint16_t sel_text;
  uint16_t sel_dim;
  uint16_t badge_bg;
  uint16_t badge_text;
  uint16_t accent;
  uint16_t ok;
  uint16_t warn;
  uint16_t err;
  uint16_t bubble_in;
  uint16_t bubble_out;
  uint16_t sender[6];
};

// Name of role i ("bg".."sender5"), or nullptr if i is out of range.
const char* roleName(int i);

// Read/write access to role i of t, so an editor can walk every color by
// index. Out-of-range i returns bg (callers should check roleName(i) first).
uint16_t& role(Theme& t, int i);

// Built-in themes: Midnight (default), High Contrast, Amber, Day.
constexpr int builtinCount() { return 4; }
const Theme& builtin(int i);  // clamped to 0..builtinCount()-1

// 16-color editor palette: black, white, 3 greys, red, orange, amber,
// yellow, green, teal, cyan, blue, navy, purple, pink (RGB565).
extern const uint16_t kPalette[16];
constexpr int paletteCount() { return 16; }

// Stable sender color for a contact name: FNV-1a hash of the name, mod 6,
// indexed into theme.sender.
uint16_t senderColor(const Theme& theme, const char* name);

enum ThemeId : uint8_t {
  kThemeMidnight = 0,
  kThemeHighContrast = 1,
  kThemeAmber = 2,
  kThemeDay = 3,
  kThemeCustom = 4
};

enum TextSize : uint8_t {
  kTextLarge = 0,
  kTextCompact = 1
};

struct DisplaySettings {
  uint8_t theme;     // 0..3 built-in, 4 = custom
  uint8_t text_size; // 0 Large, 1 Compact
  Theme custom;
};

// Midnight, Large, custom = copy of Midnight named "Custom".
DisplaySettings defaults();

// The theme in effect: the custom one for kThemeCustom, else the built-in.
const Theme& activeTheme(const DisplaySettings& ds);

// Writes 'C','M','U','I', version 1, theme, text_size, the 25 custom colors
// (RGB565 LE), the 16-byte custom name, then a 16-bit checksum (sum of all
// preceding bytes, LE). Returns bytes written, or 0 if out/cap is too small.
size_t serialize(const DisplaySettings& ds, uint8_t* out, size_t cap);

// Parses a serialize() blob. On wrong magic/version/length/checksum or an
// out-of-range theme/text_size it returns false and leaves out at defaults().
bool deserialize(const uint8_t* data, size_t len, DisplaySettings& out);

}  // namespace ui
}  // namespace cm
