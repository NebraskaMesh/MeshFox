// CardMesh theme and display settings. See theme.h. Pure C++17, no Arduino.
#include "ui/theme.h"

#include <string.h>

namespace cm {
namespace ui {

namespace {

// ---------------------------------------------------------------------------
// Built-in themes (RGB values from the design doc, packed to RGB565)
// ---------------------------------------------------------------------------

constexpr Theme kMidnight = {
    "Midnight",
    rgb565(0x0B, 0x0F, 0x14),  // bg
    rgb565(0xE8, 0xED, 0xF2),  // text
    rgb565(0xA9, 0xB6, 0xC4),  // text_dim
    rgb565(0x1B, 0x24, 0x30),  // bar_bg
    rgb565(0xCF, 0xD8, 0xE3),  // bar_text
    rgb565(0x12, 0x19, 0x22),  // tab_bg
    rgb565(0x2F, 0x6F, 0xD6),  // tab_on_bg
    rgb565(0xFF, 0xFF, 0xFF),  // tab_on_text
    rgb565(0x1D, 0x3F, 0x73),  // sel_bg
    rgb565(0xFF, 0xFF, 0xFF),  // sel_text
    rgb565(0xC9, 0xDC, 0xF5),  // sel_dim
    rgb565(0xF0, 0xB4, 0x29),  // badge_bg
    rgb565(0x2A, 0x1D, 0x00),  // badge_text
    rgb565(0xF0, 0xB4, 0x29),  // accent
    rgb565(0x97, 0xC4, 0x59),  // ok
    rgb565(0xEF, 0x9F, 0x27),  // warn
    rgb565(0xE2, 0x4B, 0x4A),  // err
    rgb565(0x18, 0x21, 0x2C),  // bubble_in
    rgb565(0x1D, 0x3F, 0x73),  // bubble_out
    {  // senders
      rgb565(0x5D, 0xCA, 0xA5),
      rgb565(0xED, 0x93, 0xB1),
      rgb565(0x85, 0xB7, 0xEB),
      rgb565(0xFA, 0xC7, 0x75),
      rgb565(0xAF, 0xA9, 0xEC),
      rgb565(0xF0, 0x99, 0x7B)
    }
};

constexpr Theme kHighContrast = {
    "High Contrast",
    rgb565(0x00, 0x00, 0x00),  // bg
    rgb565(0xFF, 0xFF, 0xFF),  // text
    rgb565(0xD0, 0xD0, 0xD0),  // text_dim
    rgb565(0xFF, 0xFF, 0xFF),  // bar_bg
    rgb565(0x00, 0x00, 0x00),  // bar_text
    rgb565(0x00, 0x00, 0x00),  // tab_bg
    rgb565(0xFF, 0xFF, 0x00),  // tab_on_bg
    rgb565(0x00, 0x00, 0x00),  // tab_on_text
    rgb565(0xFF, 0xFF, 0x00),  // sel_bg
    rgb565(0x00, 0x00, 0x00),  // sel_text
    rgb565(0x00, 0x00, 0x00),  // sel_dim
    rgb565(0xFF, 0xFF, 0x00),  // badge_bg
    rgb565(0x00, 0x00, 0x00),  // badge_text
    rgb565(0xFF, 0xFF, 0x00),  // accent
    rgb565(0x00, 0xFF, 0x00),  // ok
    rgb565(0xFF, 0xA5, 0x00),  // warn
    rgb565(0xFF, 0x40, 0x40),  // err
    rgb565(0x20, 0x20, 0x20),  // bubble_in
    rgb565(0x00, 0x3A, 0x80),  // bubble_out
    {  // senders
      rgb565(0x00, 0xFF, 0xFF),
      rgb565(0xFF, 0x80, 0xFF),
      rgb565(0x80, 0xFF, 0x80),
      rgb565(0xFF, 0xFF, 0x80),
      rgb565(0xFF, 0xB0, 0x60),
      rgb565(0xA0, 0xC0, 0xFF)
    }
};

constexpr Theme kAmber = {
    "Amber",
    rgb565(0x00, 0x00, 0x00),  // bg
    rgb565(0xFF, 0xB0, 0x00),  // text
    rgb565(0xB0, 0x78, 0x00),  // text_dim
    rgb565(0x2A, 0x1A, 0x00),  // bar_bg
    rgb565(0xFF, 0xB0, 0x00),  // bar_text
    rgb565(0x12, 0x0A, 0x00),  // tab_bg
    rgb565(0xFF, 0xB0, 0x00),  // tab_on_bg
    rgb565(0x00, 0x00, 0x00),  // tab_on_text
    rgb565(0x4A, 0x30, 0x00),  // sel_bg
    rgb565(0xFF, 0xD0, 0x60),  // sel_text
    rgb565(0xE0, 0xA0, 0x40),  // sel_dim
    rgb565(0xFF, 0xB0, 0x00),  // badge_bg
    rgb565(0x00, 0x00, 0x00),  // badge_text
    rgb565(0xFF, 0xD0, 0x60),  // accent
    rgb565(0xFF, 0xD0, 0x60),  // ok
    rgb565(0xFF, 0x80, 0x00),  // warn
    rgb565(0xFF, 0x40, 0x00),  // err
    rgb565(0x1A, 0x10, 0x00),  // bubble_in
    rgb565(0x3A, 0x26, 0x00),  // bubble_out
    {  // senders
      rgb565(0xFF, 0xD0, 0x60),
      rgb565(0xFF, 0x9A, 0x40),
      rgb565(0xFF, 0xC0, 0x80),
      rgb565(0xE0, 0xB0, 0x00),
      rgb565(0xFF, 0xE0, 0xA0),
      rgb565(0xFF, 0x7A, 0x30)
    }
};

constexpr Theme kDay = {
    "Day",
    rgb565(0xF4, 0xF6, 0xF8),  // bg
    rgb565(0x11, 0x11, 0x11),  // text
    rgb565(0x4A, 0x55, 0x60),  // text_dim
    rgb565(0xDD, 0xE3, 0xEA),  // bar_bg
    rgb565(0x11, 0x11, 0x11),  // bar_text
    rgb565(0xE8, 0xED, 0xF2),  // tab_bg
    rgb565(0x18, 0x5F, 0xA5),  // tab_on_bg
    rgb565(0xFF, 0xFF, 0xFF),  // tab_on_text
    rgb565(0xB5, 0xD4, 0xF4),  // sel_bg
    rgb565(0x04, 0x2C, 0x53),  // sel_text
    rgb565(0x0C, 0x44, 0x7C),  // sel_dim
    rgb565(0xBA, 0x75, 0x17),  // badge_bg
    rgb565(0xFF, 0xFF, 0xFF),  // badge_text
    rgb565(0x18, 0x5F, 0xA5),  // accent
    rgb565(0x3B, 0x6D, 0x11),  // ok
    rgb565(0x85, 0x4F, 0x0B),  // warn
    rgb565(0xA3, 0x2D, 0x2D),  // err
    rgb565(0xFF, 0xFF, 0xFF),  // bubble_in
    rgb565(0xE6, 0xF1, 0xFB),  // bubble_out
    {  // senders
      rgb565(0x0F, 0x6E, 0x56),
      rgb565(0x99, 0x35, 0x56),
      rgb565(0x18, 0x5F, 0xA5),
      rgb565(0x85, 0x4F, 0x0B),
      rgb565(0x53, 0x4A, 0xB7),
      rgb565(0x99, 0x3C, 0x1D)
    }
};

const Theme* const kBuiltins[4] = { &kMidnight, &kHighContrast, &kAmber, &kDay };

// Const read of a role, mirroring role() (which must return a reference).
uint16_t colorAt(const Theme& t, int i) {
  switch (i) {
    case kRoleBg: return t.bg;
    case kRoleText: return t.text;
    case kRoleTextDim: return t.text_dim;
    case kRoleBarBg: return t.bar_bg;
    case kRoleBarText: return t.bar_text;
    case kRoleTabBg: return t.tab_bg;
    case kRoleTabOnBg: return t.tab_on_bg;
    case kRoleTabOnText: return t.tab_on_text;
    case kRoleSelBg: return t.sel_bg;
    case kRoleSelText: return t.sel_text;
    case kRoleSelDim: return t.sel_dim;
    case kRoleBadgeBg: return t.badge_bg;
    case kRoleBadgeText: return t.badge_text;
    case kRoleAccent: return t.accent;
    case kRoleOk: return t.ok;
    case kRoleWarn: return t.warn;
    case kRoleErr: return t.err;
    case kRoleBubbleIn: return t.bubble_in;
    case kRoleBubbleOut: return t.bubble_out;
    case kRoleSender0: return t.sender[0];
    case kRoleSender1: return t.sender[1];
    case kRoleSender2: return t.sender[2];
    case kRoleSender3: return t.sender[3];
    case kRoleSender4: return t.sender[4];
    case kRoleSender5: return t.sender[5];
    default: return t.bg;
  }
}

void copyStr(char* dst, size_t cap, const char* src) {
  size_t n = strlen(src);
  if (n >= cap) n = cap - 1;
  memcpy(dst, src, n);
  dst[n] = 0;
}

const uint8_t kMagic[4] = { 'C', 'M', 'U', 'I' };
constexpr uint8_t kVersion = 1;
// magic 4 + version 1 + theme 1 + text_size 1 + colors 50 + name 16 + sum 2
constexpr size_t kBlobSize = 75;

}  // namespace

const char* roleName(int i) {
  static const char* const kNames[kRoleCount] = {
      "bg",         "text",       "text_dim",   "bar_bg",      "bar_text",
      "tab_bg",     "tab_on_bg",  "tab_on_text", "sel_bg",     "sel_text",
      "sel_dim",    "badge_bg",   "badge_text", "accent",      "ok",
      "warn",       "err",        "bubble_in",  "bubble_out",  "sender0",
      "sender1",    "sender2",    "sender3",    "sender4",     "sender5"
  };
  if (i < 0 || i >= kRoleCount) return nullptr;
  return kNames[i];
}

uint16_t& role(Theme& t, int i) {
  switch (i) {
    case kRoleBg: return t.bg;
    case kRoleText: return t.text;
    case kRoleTextDim: return t.text_dim;
    case kRoleBarBg: return t.bar_bg;
    case kRoleBarText: return t.bar_text;
    case kRoleTabBg: return t.tab_bg;
    case kRoleTabOnBg: return t.tab_on_bg;
    case kRoleTabOnText: return t.tab_on_text;
    case kRoleSelBg: return t.sel_bg;
    case kRoleSelText: return t.sel_text;
    case kRoleSelDim: return t.sel_dim;
    case kRoleBadgeBg: return t.badge_bg;
    case kRoleBadgeText: return t.badge_text;
    case kRoleAccent: return t.accent;
    case kRoleOk: return t.ok;
    case kRoleWarn: return t.warn;
    case kRoleErr: return t.err;
    case kRoleBubbleIn: return t.bubble_in;
    case kRoleBubbleOut: return t.bubble_out;
    case kRoleSender0: return t.sender[0];
    case kRoleSender1: return t.sender[1];
    case kRoleSender2: return t.sender[2];
    case kRoleSender3: return t.sender[3];
    case kRoleSender4: return t.sender[4];
    case kRoleSender5: return t.sender[5];
    default: return t.bg;  // out of range; callers check roleName(i) first
  }
}

const Theme& builtin(int i) {
  if (i < 0) i = 0;
  if (i >= builtinCount()) i = builtinCount() - 1;
  return *kBuiltins[i];
}

const uint16_t kPalette[16] = {
    rgb565(0x00, 0x00, 0x00),  // black
    rgb565(0xFF, 0xFF, 0xFF),  // white
    rgb565(0x30, 0x30, 0x30),  // grey dark
    rgb565(0x80, 0x80, 0x80),  // grey mid
    rgb565(0xD0, 0xD0, 0xD0),  // grey light
    rgb565(0xFF, 0x40, 0x40),  // red
    rgb565(0xFF, 0x80, 0x00),  // orange
    rgb565(0xFF, 0xB0, 0x00),  // amber
    rgb565(0xFF, 0xFF, 0x00),  // yellow
    rgb565(0x40, 0xC0, 0x40),  // green
    rgb565(0x00, 0xA0, 0xA0),  // teal
    rgb565(0x00, 0xFF, 0xFF),  // cyan
    rgb565(0x30, 0x60, 0xD0),  // blue
    rgb565(0x10, 0x20, 0x70),  // navy
    rgb565(0xA0, 0x40, 0xE0),  // purple
    rgb565(0xF0, 0x60, 0xA0)   // pink
};

uint16_t senderColor(const Theme& theme, const char* name) {
  (void)theme;  // reserved for per-theme sender overrides
  uint32_t h = 2166136261u;  // FNV-1a 32-bit
  for (const char* p = name; p && *p; ++p) {
    h ^= static_cast<uint8_t>(*p);
    h *= 16777619u;
  }
  return theme.sender[h % 6];
}

DisplaySettings defaults() {
  DisplaySettings ds;
  ds.theme = kThemeMidnight;
  ds.text_size = kTextLarge;
  ds.custom = builtin(kThemeMidnight);
  copyStr(ds.custom.name, sizeof(ds.custom.name), "Custom");
  return ds;
}

const Theme& activeTheme(const DisplaySettings& ds) {
  if (ds.theme == kThemeCustom) return ds.custom;
  if (ds.theme < static_cast<uint8_t>(builtinCount())) return builtin(ds.theme);
  return builtin(kThemeMidnight);
}

size_t serialize(const DisplaySettings& ds, uint8_t* out, size_t cap) {
  if (!out || cap < kBlobSize) return 0;
  size_t p = 0;
  memcpy(out + p, kMagic, 4);
  p += 4;
  out[p++] = kVersion;
  out[p++] = ds.theme;
  out[p++] = ds.text_size;
  for (int i = 0; i < roleCount(); ++i) {
    uint16_t v = colorAt(ds.custom, i);
    out[p++] = static_cast<uint8_t>(v & 0xFF);
    out[p++] = static_cast<uint8_t>(v >> 8);
  }
  memcpy(out + p, ds.custom.name, sizeof(ds.custom.name));
  p += sizeof(ds.custom.name);
  uint16_t sum = 0;
  for (size_t i = 0; i < p; ++i) sum = static_cast<uint16_t>(sum + out[i]);
  out[p++] = static_cast<uint8_t>(sum & 0xFF);
  out[p++] = static_cast<uint8_t>(sum >> 8);
  return p;
}

bool deserialize(const uint8_t* data, size_t len, DisplaySettings& out) {
  out = defaults();
  if (!data || len != kBlobSize) return false;
  if (memcmp(data, kMagic, 4) != 0) return false;
  if (data[4] != kVersion) return false;
  uint8_t theme = data[5];
  uint8_t text_size = data[6];
  if (theme > kThemeCustom) return false;
  if (text_size > kTextCompact) return false;
  uint16_t sum = 0;
  for (size_t i = 0; i + 2 < len; ++i) sum = static_cast<uint16_t>(sum + data[i]);
  uint16_t stored = static_cast<uint16_t>(data[len - 2] | (data[len - 1] << 8));
  if (sum != stored) return false;
  const uint8_t* colors = data + 7;
  for (int i = 0; i < roleCount(); ++i) {
    role(out.custom, i) =
        static_cast<uint16_t>(colors[2 * i] | (colors[2 * i + 1] << 8));
  }
  memcpy(out.custom.name, colors + 2 * roleCount(), sizeof(out.custom.name));
  out.custom.name[sizeof(out.custom.name) - 1] = 0;
  out.theme = theme;
  out.text_size = text_size;
  return true;
}

}  // namespace ui
}  // namespace cm
