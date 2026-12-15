// Unity tests for the theme and display settings model (src/ui/theme.cpp).
// Pure C++17 tests: no Arduino, no drawing. Placeholders only: Alice, Bob,
// N0CALL.
#include <unity.h>
#include <string.h>
#include "ui/theme.h"

using namespace cm::ui;

void setUp(void) {}
void tearDown(void) {}

// ---------------------------------------------------------------------------
// rgb565 packing
// ---------------------------------------------------------------------------

void test_rgb565_packing(void) {
  TEST_ASSERT_EQUAL_UINT(0xFFFFu, rgb565(0xFF, 0xFF, 0xFF));
  TEST_ASSERT_EQUAL_UINT(0xF5A5u, rgb565(0xF0, 0xB4, 0x29));  // Midnight accent
  TEST_ASSERT_EQUAL_UINT(0x19EEu, rgb565(0x1D, 0x3F, 0x73));  // Midnight sel_bg
  TEST_ASSERT_EQUAL_UINT(0x0000u, rgb565(0x00, 0x00, 0x00));
}

// ---------------------------------------------------------------------------
// Built-in themes
// ---------------------------------------------------------------------------

void test_builtin_names_and_count(void) {
  TEST_ASSERT_EQUAL_UINT(4u, (unsigned)builtinCount());
  TEST_ASSERT_EQUAL_STRING("Midnight", builtin(0).name);
  TEST_ASSERT_EQUAL_STRING("High Contrast", builtin(1).name);
  TEST_ASSERT_EQUAL_STRING("Amber", builtin(2).name);
  TEST_ASSERT_EQUAL_STRING("Day", builtin(3).name);
  // Out-of-range indices clamp instead of running off the array.
  TEST_ASSERT_EQUAL_STRING("Midnight", builtin(-5).name);
  TEST_ASSERT_EQUAL_STRING("Day", builtin(99).name);
}

void test_builtin_role_values(void) {
  const Theme& m = builtin(0);
  TEST_ASSERT_EQUAL_UINT(rgb565(0x0B, 0x0F, 0x14), m.bg);
  TEST_ASSERT_EQUAL_UINT(rgb565(0xE8, 0xED, 0xF2), m.text);
  TEST_ASSERT_EQUAL_UINT(rgb565(0xF0, 0xB4, 0x29), m.accent);
  TEST_ASSERT_EQUAL_UINT(rgb565(0x1D, 0x3F, 0x73), m.bubble_out);
  TEST_ASSERT_EQUAL_UINT(rgb565(0x5D, 0xCA, 0xA5), m.sender[0]);
  TEST_ASSERT_EQUAL_UINT(rgb565(0xF0, 0x99, 0x7B), m.sender[5]);

  const Theme& hc = builtin(1);
  TEST_ASSERT_EQUAL_UINT(rgb565(0xFF, 0xFF, 0x00), hc.tab_on_bg);
  TEST_ASSERT_EQUAL_UINT(rgb565(0x00, 0x3A, 0x80), hc.bubble_out);

  const Theme& a = builtin(2);
  TEST_ASSERT_EQUAL_UINT(rgb565(0xFF, 0xB0, 0x00), a.text);
  TEST_ASSERT_EQUAL_UINT(rgb565(0x12, 0x0A, 0x00), a.tab_bg);

  const Theme& d = builtin(3);
  TEST_ASSERT_EQUAL_UINT(rgb565(0xB5, 0xD4, 0xF4), d.sel_bg);
  TEST_ASSERT_EQUAL_UINT(rgb565(0xE6, 0xF1, 0xFB), d.bubble_out);
  TEST_ASSERT_EQUAL_UINT(rgb565(0x99, 0x3C, 0x1D), d.sender[5]);
}

// ---------------------------------------------------------------------------
// Role walking (editor support)
// ---------------------------------------------------------------------------

void test_role_walks_all_roles(void) {
  TEST_ASSERT_EQUAL_UINT(25u, (unsigned)roleCount());
  TEST_ASSERT_NULL(roleName(-1));
  TEST_ASSERT_NULL(roleName(roleCount()));
  TEST_ASSERT_EQUAL_STRING("bg", roleName(0));
  TEST_ASSERT_EQUAL_STRING("sender0", roleName(19));
  TEST_ASSERT_EQUAL_STRING("sender5", roleName(24));

  Theme t = builtin(0);
  for (int i = 0; i < roleCount(); ++i) {
    TEST_ASSERT_NOT_NULL(roleName(i));
    role(t, i) = 0xBEEFu;  // write through the index
    TEST_ASSERT_EQUAL_UINT(0xBEEFu, role(t, i));
  }
  // Writes through role() really change the struct fields.
  t = builtin(0);
  role(t, kRoleBg) = 0x1111u;
  TEST_ASSERT_EQUAL_UINT(0x1111u, t.bg);
  role(t, kRoleErr) = 0x2222u;
  TEST_ASSERT_EQUAL_UINT(0x2222u, t.err);
  role(t, kRoleSender0) = 0x3333u;
  TEST_ASSERT_EQUAL_UINT(0x3333u, t.sender[0]);
  role(t, kRoleSender5) = 0x4444u;
  TEST_ASSERT_EQUAL_UINT(0x4444u, t.sender[5]);
}

// ---------------------------------------------------------------------------
// Sender colors
// ---------------------------------------------------------------------------

void test_sender_color_stable_and_spread(void) {
  const Theme& t = builtin(0);
  uint16_t alice = senderColor(t, "Alice");
  TEST_ASSERT_EQUAL_UINT(alice, senderColor(t, "Alice"));  // stable
  uint16_t bob = senderColor(t, "Bob");
  uint16_t n0 = senderColor(t, "N0CALL");

  // Every result must be one of the six sender colors.
  const char* names[3] = { "Alice", "Bob", "N0CALL" };
  for (int k = 0; k < 3; ++k) {
    uint16_t c = senderColor(t, names[k]);
    bool found = false;
    for (int i = 0; i < 6; ++i) {
      if (c == t.sender[i]) found = true;
    }
    TEST_ASSERT_TRUE_MESSAGE(found, names[k]);
  }

  // At least two of the three placeholders get different colors.
  uint16_t seen[3] = { alice, bob, n0 };
  int distinct = 0;
  for (int k = 0; k < 3; ++k) {
    bool dup = false;
    for (int j = 0; j < k; ++j) {
      if (seen[j] == seen[k]) dup = true;
    }
    if (!dup) ++distinct;
  }
  TEST_ASSERT_TRUE_MESSAGE(distinct >= 2, "sender colors collide");
}

// ---------------------------------------------------------------------------
// Defaults and activeTheme
// ---------------------------------------------------------------------------

void test_defaults_and_active_theme(void) {
  DisplaySettings ds = defaults();
  TEST_ASSERT_EQUAL_UINT(kThemeMidnight, ds.theme);
  TEST_ASSERT_EQUAL_UINT(kTextLarge, ds.text_size);
  TEST_ASSERT_EQUAL_STRING("Custom", ds.custom.name);
  TEST_ASSERT_EQUAL_UINT(builtin(0).bg, ds.custom.bg);
  TEST_ASSERT_EQUAL_UINT(builtin(0).sender[3], ds.custom.sender[3]);

  TEST_ASSERT_EQUAL_UINT(builtin(0).bg, activeTheme(ds).bg);

  ds.theme = kThemeDay;
  TEST_ASSERT_EQUAL_UINT(builtin(3).accent, activeTheme(ds).accent);

  ds.theme = kThemeCustom;
  ds.custom.accent = 0x0BADu;
  TEST_ASSERT_EQUAL_UINT(0x0BADu, activeTheme(ds).accent);
}

// ---------------------------------------------------------------------------
// Palette
// ---------------------------------------------------------------------------

void test_editor_palette(void) {
  TEST_ASSERT_EQUAL_UINT(16u, (unsigned)paletteCount());
  TEST_ASSERT_EQUAL_UINT(0x0000u, kPalette[0]);   // black
  TEST_ASSERT_EQUAL_UINT(0xFFFFu, kPalette[1]);   // white
  TEST_ASSERT_EQUAL_UINT(0xFFE0u, kPalette[8]);   // yellow
}

// ---------------------------------------------------------------------------
// serialize / deserialize
// ---------------------------------------------------------------------------

void test_serialize_round_trip_with_custom_colors(void) {
  DisplaySettings ds = defaults();
  ds.theme = kThemeCustom;
  ds.text_size = kTextCompact;
  ds.custom.bg = rgb565(0x01, 0x02, 0x03);
  ds.custom.accent = 0x1234u;
  ds.custom.sender[2] = 0xABCDu;

  uint8_t buf[128];
  size_t n = serialize(ds, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_UINT(75u, (unsigned)n);
  TEST_ASSERT_EQUAL_UINT('C', buf[0]);
  TEST_ASSERT_EQUAL_UINT('I', buf[3]);
  TEST_ASSERT_EQUAL_UINT(1u, buf[4]);

  DisplaySettings got{};  // zeroed; deserialize must fill it
  TEST_ASSERT_TRUE(deserialize(buf, n, got));
  TEST_ASSERT_EQUAL_UINT(ds.theme, got.theme);
  TEST_ASSERT_EQUAL_UINT(ds.text_size, got.text_size);
  TEST_ASSERT_EQUAL_STRING(ds.custom.name, got.custom.name);
  for (int i = 0; i < roleCount(); ++i) {
    TEST_ASSERT_EQUAL_UINT(role(ds.custom, i), role(got.custom, i));
  }

  // Too-small buffer writes nothing.
  TEST_ASSERT_EQUAL_UINT(0u, (unsigned)serialize(ds, buf, 10));
}

void test_deserialize_rejects_bad_input(void) {
  DisplaySettings good = defaults();
  uint8_t buf[128];
  size_t n = serialize(good, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_UINT(75u, (unsigned)n);

  DisplaySettings got{};

  // Bad magic.
  uint8_t bad[128];
  memcpy(bad, buf, n);
  bad[0] ^= 0xFF;
  TEST_ASSERT_FALSE(deserialize(bad, n, got));
  TEST_ASSERT_EQUAL_UINT(kThemeMidnight, got.theme);  // left at defaults

  // Bad version.
  memcpy(bad, buf, n);
  bad[4] = 2;
  TEST_ASSERT_FALSE(deserialize(bad, n, got));

  // Bad checksum (flip a color byte; fields stay in range).
  memcpy(bad, buf, n);
  bad[10] ^= 0xFF;
  TEST_ASSERT_FALSE(deserialize(bad, n, got));
  TEST_ASSERT_EQUAL_UINT(kTextLarge, got.text_size);

  // Truncated (too short and empty).
  TEST_ASSERT_FALSE(deserialize(buf, n - 1, got));
  TEST_ASSERT_FALSE(deserialize(buf, 0, got));

  // Out-of-range theme.
  memcpy(bad, buf, n);
  bad[5] = 9;
  TEST_ASSERT_FALSE(deserialize(bad, n, got));
  TEST_ASSERT_EQUAL_UINT(kThemeMidnight, got.theme);
  TEST_ASSERT_EQUAL_UINT(kTextLarge, got.text_size);
  TEST_ASSERT_EQUAL_STRING("Custom", got.custom.name);

  // Out-of-range text size.
  memcpy(bad, buf, n);
  bad[6] = 7;
  TEST_ASSERT_FALSE(deserialize(bad, n, got));

  // Null data.
  TEST_ASSERT_FALSE(deserialize(nullptr, n, got));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_rgb565_packing);
  RUN_TEST(test_builtin_names_and_count);
  RUN_TEST(test_builtin_role_values);
  RUN_TEST(test_role_walks_all_roles);
  RUN_TEST(test_sender_color_stable_and_spread);
  RUN_TEST(test_defaults_and_active_theme);
  RUN_TEST(test_editor_palette);
  RUN_TEST(test_serialize_round_trip_with_custom_colors);
  RUN_TEST(test_deserialize_rejects_bad_input);
  return UNITY_END();
}
