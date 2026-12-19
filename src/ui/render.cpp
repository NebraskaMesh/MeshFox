// MeshFox renderer. Draws one ui::App snapshot onto the 240x135 canvas.
// All colors come from the Theme in DisplaySettings; text_size picks the
// Large (DejaVu12/9) or Compact (6x8) layout. Reads App getters and
// StatusInfo only; all logic lives in App.

#include "render.h"

#include <Arduino.h>
#include <string.h>

#include "strings.h"
#include "core/geo.h"
#include "core/utf8.h"
#include "emoji.h"
#include "logo.h"
#include "fox.h"
#include <math.h>

namespace cm {
namespace ui {

namespace {

// ---------------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------------

const lgfx::IFont* g_big = &fonts::DejaVu12;
const lgfx::IFont* g_small = &fonts::DejaVu9;

constexpr int kLineMax = 64;  // max chars per wrapped line (buffers below)

// ---------------------------------------------------------------------------
// Text with emoji. User text is UTF-8: runs of ordinary characters go to the
// font; emoji clusters (base + skin tone / ZWJ parts / flag pair) are drawn
// from the Twemoji bitmaps, scaled to the font height. Joiners and variation
// selectors on their own are invisible; bad bytes show as '?'.
// ---------------------------------------------------------------------------

int emojiPx(M5Canvas& c) {
  int h = (int)c.fontHeight();
  return h >= emoji::kSize ? emoji::kSize : (h < 7 ? 7 : h);
}

void drawEmoji(M5Canvas& c, const uint16_t* bmp, int x, int y, int sz) {
  for (int j = 0; j < sz; j++) {
    const int sy = j * emoji::kSize / sz;
    for (int i = 0; i < sz; i++) {
      const uint16_t v = bmp[sy * emoji::kSize + i * emoji::kSize / sz];
      if (v) c.drawPixel(x + i, y + j, v);
    }
  }
}

// Walks s (at most n bytes). For each text run calls run(buf, len); for each
// emoji cluster calls emo(bitmap or nullptr).
template <typename RunF, typename EmoF>
void walkText(const char* s, size_t n, RunF run, EmoF emo) {
  char buf[96];
  size_t bl = 0;
  const char* p = s;
  const size_t len = strlen(s);
  const char* end = s + (n < len ? n : len);  // n = (size_t)-1: the whole string
  auto flush = [&]() {
    if (bl) {
      buf[bl] = 0;
      run(buf, bl);
      bl = 0;
    }
  };
  while (p < end && *p) {
    const char* start = p;
    uint32_t cp = utf8::next(p);
    if (cp == 0) break;
    if (utf8::isEmojiBase(cp) && !(cp >= 0x2190 && cp <= 0x21FF && !emoji::find(cp))) {
      utf8::skipClusterTail(p, cp);
      flush();
      const uint16_t* bmp = emoji::find(cp);
      if (!bmp && cp >= 0x1F1E6 && cp <= 0x1F1FF) bmp = emoji::find(0x1F3F3);  // flags: white flag
      emo(bmp);
      continue;
    }
    if (cp == 0x200D || utf8::isClusterTail(cp)) continue;  // invisible on its own
    if (cp == 0xFFFD) {
      if (bl + 1 >= sizeof(buf)) flush();
      buf[bl++] = '?';
      continue;
    }
    size_t len = (size_t)(p - start);
    if (bl + len >= sizeof(buf)) flush();
    memcpy(buf + bl, start, len);
    bl += len;
  }
  flush();
}

int textW(M5Canvas& c, const char* s, size_t n = (size_t)-1) {
  int w = 0;
  const int em = emojiPx(c);
  walkText(s, n, [&](const char* r, size_t) { w += (int)c.textWidth(r); }, [&](const uint16_t*) { w += em + 1; });
  return w;
}

// Draws s with its top-left at (x, y) in the current font and text color.
void drawText(M5Canvas& c, const char* s, int x, int y, size_t n = (size_t)-1) {
  const int em = emojiPx(c);
  const int ey = y + ((int)c.fontHeight() - em) / 2;
  walkText(
      s, n,
      [&](const char* r, size_t) {
        c.drawString(r, x, y);
        x += (int)c.textWidth(r);
      },
      [&](const uint16_t* bmp) {
        if (bmp) drawEmoji(c, bmp, x, ey, em);
        else c.drawRect(x + 1, ey + 1, em - 2, em - 2, 0x8410);  // unknown emoji: a box
        x += em + 1;
      });
}

// Bytes of s that fit max_w pixels without cutting a character or emoji.
size_t fitWidth(M5Canvas& c, const char* s, int max_w) {
  size_t ok = 0;
  const char* p = s;
  while (*p) {
    const char* q = p;
    uint32_t cp = utf8::next(q);
    if (utf8::isEmojiBase(cp)) utf8::skipClusterTail(q, cp);
    if (textW(c, s, (size_t)(q - s)) > max_w) break;
    ok = (size_t)(q - s);
    p = q;
  }
  return ok;
}

// Greedy word wrap by pixel width of the CURRENT font. Long words are
// hard-split. Returns the line count; lines are NUL-terminated in out.
int wrapPx(M5Canvas& c, const char* text, char out[][kLineMax], int max_lines, int max_w) {
  int n = 0;
  size_t col = 0;
  const char* p = text;
  out[0][0] = 0;
  const int space_w = textW(c, " ");
  auto newline = [&]() -> bool {
    n++;
    if (n >= max_lines) return false;
    out[n][0] = 0;
    col = 0;
    return true;
  };
  while (*p && n < max_lines) {
    while (*p == ' ') p++;
    if (!*p) break;
    const char* w = p;
    while (*w && *w != ' ') w++;
    const size_t wlen = (size_t)(w - p);
    if (col > 0) {
      // The whole word after a space on this line?
      char word[kLineMax];
      size_t take = utf8::fitBytes(p, wlen < kLineMax - 1 ? wlen : kLineMax - 1);
      memcpy(word, p, take);
      word[take] = 0;
      if (textW(c, out[n]) + space_w + textW(c, word) > max_w || col + 1 + take >= kLineMax) {
        if (!newline()) return n;
      } else {
        out[n][col++] = ' ';
        out[n][col] = 0;
      }
    }
    // Append the word, hard-splitting on width or buffer size at character
    // (emoji cluster) boundaries.
    const char* q = p;
    while (q < w) {
      char chunk[kLineMax];
      size_t room = kLineMax - 1 - col;
      size_t avail = (size_t)(w - q);
      size_t cap = utf8::fitBytes(q, avail < room ? avail : room);
      if (cap > avail) cap = avail;
      memcpy(chunk, q, cap);
      chunk[cap] = 0;
      size_t take = fitWidth(c, chunk, max_w - textW(c, out[n]));
      if (take == 0) {
        if (col == 0) {  // not even one character fits an empty line: take one anyway
          const char* r = q;
          uint32_t cp = utf8::next(r);
          if (utf8::isEmojiBase(cp)) utf8::skipClusterTail(r, cp);
          take = (size_t)(r - q);
          if (take > room) take = room;
          if (take == 0) return n + 1;
        } else {
          if (!newline()) return n;
          continue;
        }
      }
      memcpy(out[n] + col, q, take);
      col += take;
      out[n][col] = 0;
      q += take;
      if (q < w && !newline()) return n;
    }
    p = w;
  }
  return n + 1;
}

// Draw s at (x, y), cutting it with a ".." ellipsis so it fits max_w pixels.
void drawEllipsis(M5Canvas& c, const char* s, int x, int y, int max_w) {
  if (textW(c, s) <= max_w) {
    drawText(c, s, x, y);
    return;
  }
  char buf[96];
  size_t n = fitWidth(c, s, max_w - textW(c, ".."));
  if (n > sizeof(buf) - 3) n = utf8::fitBytes(s, sizeof(buf) - 3);
  memcpy(buf, s, n);
  memcpy(buf + n, "..", 3);
  drawText(c, buf, x, y);
}

// "now"/"5m"/"2h"/"3d" for ts against now_unix; empty when either is 0.
void relTime(uint32_t now_unix, uint32_t ts, char* buf, size_t cap) {
  buf[0] = 0;
  if (!now_unix || !ts) return;
  uint32_t d = now_unix > ts ? now_unix - ts : 0;
  if (d < 60) snprintf(buf, cap, "now");
  else if (d < 3600) snprintf(buf, cap, "%lum", (unsigned long)(d / 60));
  else if (d < 86400) snprintf(buf, cap, "%luh", (unsigned long)(d / 3600));
  else snprintf(buf, cap, "%lud", (unsigned long)(d / 86400));
}

char msgStatusMark(model::MsgStatus st) {
  switch (st) {
    case model::MsgStatus::Pending: return '.';
    case model::MsgStatus::Sent: return '>';
    case model::MsgStatus::Delivered: return '+';
    case model::MsgStatus::Failed: return '!';
  }
  return ' ';
}

// --- Primitive glyphs (no font glyphs needed; DejaVu covers 0x20-0x7e only) --

// Unread envelope, ~12x8 px at (x, y+3) inside a 14 px bar.
void drawEnvelope(M5Canvas& c, int x, int y, uint16_t col) {
  c.drawRect(x, y + 3, 11, 8, col);
  c.drawLine(x, y + 3, x + 5, y + 7, col);
  c.drawLine(x + 10, y + 3, x + 5, y + 7, col);
}

// Local clock settings for this frame (set at the top of renderApp).
int32_t g_utc_off = 0;
bool g_hour24 = true;

// "13:05" or "1:05p" for a UTC time, in local time.
void hhmm(uint32_t utc, char* buf, size_t cap) {
  int64_t local = (int64_t)utc + g_utc_off;
  uint32_t secs = (uint32_t)(((local % 86400) + 86400) % 86400);
  unsigned h = secs / 3600, m = (secs / 60) % 60;
  if (g_hour24) {
    snprintf(buf, cap, "%02u:%02u", h, m);
  } else {
    unsigned h12 = h % 12 == 0 ? 12 : h % 12;
    snprintf(buf, cap, "%u:%02u%c", h12, m, h < 12 ? 'a' : 'p');
  }
}

// 4-bar signal glyph, 11x11 px with the bottom at y+11. filled = bars lit.
void drawSignal(M5Canvas& c, int x, int y, int filled, uint16_t on, uint16_t off) {
  for (int i = 0; i < 4; i++) {
    int h = 4 + i * 2;
    uint16_t col = i < filled ? on : off;
    c.fillRect(x + i * 3, y + 11 - h, 2, h, col);
  }
}

// Battery icon, 16x9 px (body + nub) with the top at y+2.
void drawBattery(M5Canvas& c, int x, int y, int pct, uint16_t line, uint16_t fill) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  c.drawRect(x, y + 2, 14, 9, line);
  c.fillRect(x + 14, y + 4, 2, 5, line);
  int iw = 10 * pct / 100;
  if (iw > 0) c.fillRect(x + 2, y + 4, iw, 5, fill);
}

// Lightning bolt, 7x10 px with the top at y, drawn row by row so it is crisp.
void drawBolt(M5Canvas& c, int x, int y, uint16_t col) {
  static const uint8_t kRows[][2] = {{4, 3}, {3, 3}, {2, 3}, {1, 3}, {0, 7},
                                     {3, 3}, {2, 3}, {1, 3}, {1, 2}, {0, 2}};
  for (int r = 0; r < 10; r++) c.fillRect(x + kRows[r][0], y + r, kRows[r][1], 1, col);
}

// Glyph for a Row icon inside the 14x14 box drawn at (bx, by) by the caller.
void drawRowIcon(M5Canvas& c, uint8_t icon, int bx, int by, uint16_t col) {
  switch (icon) {
    case Public:  // globe: circle + equator
      c.drawCircle(bx + 7, by + 7, 5, col);
      c.drawFastHLine(bx + 2, by + 7, 11, col);
      break;
    case Hashtag:  // "#" from four lines
      c.drawLine(bx + 5, by + 3, bx + 4, by + 11, col);
      c.drawLine(bx + 10, by + 3, bx + 9, by + 11, col);
      c.drawFastHLine(bx + 2, by + 5, 11, col);
      c.drawFastHLine(bx + 2, by + 9, 11, col);
      break;
    case Private:  // lock: arc shackle + body
      c.drawArc(bx + 7, by + 6, 2, 3, 180, 360, col);
      c.fillRoundRect(bx + 3, by + 6, 9, 6, 1, col);
      break;
    case Direct:  // envelope with flap
      c.drawRect(bx + 1, by + 4, 12, 7, col);
      c.drawLine(bx + 1, by + 4, bx + 7, by + 8, col);
      c.drawLine(bx + 12, by + 4, bx + 7, by + 8, col);
      break;
    case Contact:  // head + shoulders
      c.fillCircle(bx + 7, by + 4, 2, col);
      c.fillRoundRect(bx + 3, by + 8, 9, 5, 2, col);
      break;
    case Setting:  // gear: ring + four teeth
      c.drawCircle(bx + 7, by + 7, 3, col);
      c.drawLine(bx + 7, by + 1, bx + 7, by + 3, col);
      c.drawLine(bx + 7, by + 11, bx + 7, by + 13, col);
      c.drawLine(bx + 1, by + 7, bx + 3, by + 7, col);
      c.drawLine(bx + 11, by + 7, bx + 13, by + 7, col);
      break;
    case Room:  // a little house
      c.fillTriangle(bx + 7, by + 2, bx + 2, by + 7, bx + 12, by + 7, col);
      c.drawRect(bx + 3, by + 7, 9, 6, col);
      c.fillRect(bx + 6, by + 9, 3, 4, col);
      break;
    case Sensor:  // a gauge: circle with a needle
      c.drawCircle(bx + 7, by + 7, 5, col);
      c.drawLine(bx + 7, by + 7, bx + 10, by + 4, col);
      c.fillCircle(bx + 7, by + 7, 1, col);
      break;
    case Repeater:  // mast with two signal ticks each side
      c.drawLine(bx + 7, by + 4, bx + 7, by + 12, col);
      c.drawLine(bx + 4, by + 13, bx + 7, by + 8, col);
      c.drawLine(bx + 10, by + 13, bx + 7, by + 8, col);
      c.fillCircle(bx + 7, by + 3, 1, col);
      c.drawLine(bx + 4, by + 1, bx + 3, by + 3, col);
      c.drawLine(bx + 3, by + 3, bx + 4, by + 5, col);
      c.drawLine(bx + 10, by + 1, bx + 11, by + 3, col);
      c.drawLine(bx + 11, by + 3, bx + 10, by + 5, col);
      break;
    default:
      break;  // None: empty box
  }
}

// ---------------------------------------------------------------------------
// Large layout (text_size == 0): DejaVu12 titles/messages/compose, DejaVu9
// small lines. Status bar y 0..13, tab row y 14..27, list y 28..120,
// compose y 107..120, hint bar y 121..134.
// ---------------------------------------------------------------------------

constexpr int kLBarH = 14;      // status bar height
constexpr int kLTabTop = 14;    // tab row top (14 px tall)
constexpr int kLCellW = 48;     // tab cell width (5 cells)
constexpr int kLListTop = 28;   // first list row
constexpr int kLRowH = 23;      // list row height
constexpr int kLListRows = 4;   // visible list rows (y 28..120)
constexpr int kLChatBottom = 106;  // bottom of the chat message area
constexpr int kLComposeTop = 107;  // compose / status band (107..120)
constexpr int kLHintTop = 121;     // hint bar top (14 px tall)
constexpr int kLBubbleMaxW = 200;  // max chat bubble width

const char* kTabsCell[5] = {strings::tab_chats_cell, strings::tab_contacts_cell,
                            strings::tab_repeaters_cell, strings::tab_gps_cell,
                            strings::tab_setup_cell};

// Large status bar: title left; envelope + count, HH:MM UTC, signal bars and
// battery icon + "44%" right to left.
void drawStatusLarge(M5Canvas& c, const StatusInfo& s, const Theme& t, const char* title) {
  c.fillRect(0, 0, 240, kLBarH, t.bar_bg);

  // Battery percent text (rightmost), then icon, signal, clock, envelope.
  // Plugged in: a bolt instead of the percent, and the battery fills up from
  // its level to full over and over. Battery switched off on USB: "USB".
  int x = 237;
  c.setFont(g_small);
  c.setTextColor(t.bar_text);
  if (s.charge == 1) {
    drawBolt(c, x - 7, 2, t.warn);
    x -= 7 + 4;
    const int frame = (int)((s.now_ms / 400) % 5);  // 0..4, 2 s a cycle
    const int pct = s.batt_pct + (100 - s.batt_pct) * frame / 4;
    drawBattery(c, x - 16, 0, pct, t.bar_text, t.ok);
  } else if (s.charge == 2) {
    c.setTextDatum(textdatum_t::top_right);
    const int pw = (int)c.textWidth("USB");
    c.drawString("USB", x, 3);
    x -= pw + 4;
    drawBattery(c, x - 16, 0, 0, t.bar_text, t.ok);
  } else {
    char ptxt[8];
    snprintf(ptxt, sizeof(ptxt), "%d%%", s.batt_pct);
    c.setTextDatum(textdatum_t::top_right);
    int pw = (int)c.textWidth(ptxt);
    c.drawString(ptxt, x, 3);
    x -= pw + 4;
    uint16_t bcol = s.batt_pct > 50 ? t.ok : (s.batt_pct > 20 ? t.warn : t.err);
    drawBattery(c, x - 16, 0, s.batt_pct, t.bar_text, bcol);
  }
  c.setTextDatum(textdatum_t::top_left);
  x -= 16 + 6;

  int filled = !s.radio_ok ? 0 : (!s.client_ready ? 2 : 4);
  drawSignal(c, x - 11, 0, filled, t.ok, t.text_dim);
  x -= 11 + 7;

  char clk[8];
  if (s.now_unix != 0) {
    hhmm(s.now_unix, clk, sizeof(clk));
  } else {
    strcpy(clk, "--:--");
  }
  c.setFont(g_big);
  c.setTextColor(t.bar_text);
  int cw = textW(c, clk);
  drawText(c, clk, x - cw, 0);
  x -= cw + 8;

  if (s.unread_total > 0) {
    char cnt[8];
    unsigned long u = s.unread_total > 9999 ? 9999 : s.unread_total;
    snprintf(cnt, sizeof(cnt), "%lu", u);
    c.setFont(g_small);
    c.setTextColor(t.bar_text);
    int kw = textW(c, cnt);
    drawText(c, cnt, x - kw, 3);
    drawEnvelope(c, x - kw - 14, 0, t.bar_text);
  }

  c.setFont(g_small);
  c.setTextDatum(textdatum_t::top_left);
  c.setTextColor(t.bar_text);
  drawEllipsis(c, title, 3, 3, x - 10 > 40 ? x - 10 : 40);
}

// Large tab row: 5 cells, the active one in tab_on colors, DejaVu9 centered.
void drawTabsLarge(M5Canvas& c, const App& app, const Theme& t) {
  int tab = app.tab();
  if (tab < 0 || tab > 4) tab = 0;
  c.setFont(g_small);
  c.setTextDatum(textdatum_t::top_left);
  for (int i = 0; i < 5; i++) {
    int cx = i * kLCellW;
    bool on = i == tab;
    c.fillRect(cx, kLTabTop, kLCellW, kLBarH, on ? t.tab_on_bg : t.tab_bg);
    int lw = textW(c, kTabsCell[i]);
    c.setTextColor(on ? t.tab_on_text : t.text_dim);
    drawText(c, kTabsCell[i], cx + (kLCellW - lw) / 2, kLTabTop + 2);
  }
}

// A filled arrow in a keycap, drawn row by row so it is crisp at this size:
// 'u'/'d' are 7 wide x 4 tall, 'l'/'r' are 4 wide x 7 tall (box 7x7 at x,y).
static void drawArrow(M5Canvas& c, int x, int y, char dir, uint16_t col) {
  for (int k = 0; k < 4; k++) {
    const int len = 2 * k + 1;  // 1, 3, 5, 7
    switch (dir) {
      case 'u': c.fillRect(x + 3 - k, y + 2 + k, len, 1, col); break;
      case 'd': c.fillRect(x + 3 - k, y + 5 - k, len, 1, col); break;
      case 'l': c.fillRect(x + 2 + k, y + 3 - k, 1, len, col); break;
      default: c.fillRect(x + 5 - k, y + 3 - k, 1, len, col); break;
    }
  }
}

// Large hint bar: the hint string split into tokens; keys get an outlined
// keycap box, words are plain dim text. All DejaVu9.
void drawHintLarge(M5Canvas& c, const App& app, const Theme& t) {
  c.fillRect(0, kLHintTop, 240, kLBarH, t.bar_bg);
  c.setFont(g_small);
  c.setTextDatum(textdatum_t::top_left);
  int y = kLHintTop + 1;

  static const char* kKeys[] = {"1-5", "N", "O", "?", "Enter", "Esc", "fn", "+", "Tab", "Opt", "f", "i", "n"};
  const char* h = app.hint();
  int x = 4;
  while (*h && x < 236) {
    while (*h == ' ') h++;
    if (!*h) break;
    const char* tok = h;
    while (*h && *h != ' ') h++;
    char buf[16];
    int tlen = (int)(h - tok);
    if (tlen > 15) tlen = 15;
    memcpy(buf, tok, tlen);
    buf[tlen] = 0;

    bool is_key = false;
    for (size_t k = 0; k < sizeof(kKeys) / sizeof(kKeys[0]); k++) {
      if (strcmp(buf, kKeys[k]) == 0) {
        is_key = true;
        break;
      }
    }
    // Arrow keys are drawn as arrows: UpDn, LtRt, Arrows (all four), with an
    // optional "Fn+" in front.
    const char* arrows = buf;
    const char* prefix = "";
    if (strncmp(buf, "Fn+", 3) == 0) {
      prefix = "Fn+";
      arrows = buf + 3;
    }
    const char* dirs = strcmp(arrows, "UpDn") == 0     ? "ud"
                       : strcmp(arrows, "LtRt") == 0   ? "lr"
                       : strcmp(arrows, "Arrows") == 0 ? "udlr"
                                                       : nullptr;
    if (dirs) {
      const int pw = *prefix ? textW(c, prefix) : 0;
      const int nd = (int)strlen(dirs);
      const int aw = nd * 9 - 2;  // 7 px per arrow, 2 px apart
      const int kw = pw + aw + 8;
      if (x + kw > 238) break;
      c.drawRoundRect(x, y, kw, 12, 3, t.text_dim);
      c.setTextColor(t.bar_text);
      if (*prefix) drawText(c, prefix, x + 4, y + 1);
      int ax = x + 4 + pw;
      for (int d = 0; d < nd; d++, ax += 9) drawArrow(c, ax, y + 2, dirs[d], t.bar_text);
      x += kw + 3;
      continue;
    }
    if (is_key) {
      int tw = textW(c, buf);
      int kw = tw + 8;
      if (x + kw > 238) break;
      c.drawRoundRect(x, y, kw, 12, 3, t.text_dim);
      c.setTextColor(t.bar_text);
      drawText(c, buf, x + 4, y + 1);
      x += kw + 3;
    } else {
      int tw = textW(c, buf);
      if (x + tw > 238) break;
      c.setTextColor(t.text_dim);
      drawText(c, buf, x, y + 1);
      x += tw + 5;
    }
  }
}

// Large list: 23 px rows, 4 visible. Each row: 14x14 rounded icon box, title
// (DejaVu12) + preview (DejaVu9), relative time and unread pill on the right,
// separator line below. The highlighted row uses the sel colors.
void drawListLarge(M5Canvas& c, const App& app, const StatusInfo& s, const Theme& t) {
  size_t rc = app.rowCount();
  size_t hl = app.highlight();
  if (rc > kMaxRows) rc = kMaxRows;
  if (hl >= rc) hl = rc ? rc - 1 : 0;
  size_t first = 0;
  if (hl >= kLListRows) first = hl - (kLListRows - 1);

  for (size_t i = first; i < rc && i < first + kLListRows; i++) {
    int y = kLListTop + (int)(i - first) * kLRowH;
    const Row& r = app.row(i);
    bool sel = i == hl;
    if (sel) c.fillRect(0, y, 240, kLRowH, t.sel_bg);

    // Right side first, to know how much room title/preview get.
    char tbuf[12];
    relTime(s.now_unix, r.last_ts, tbuf, sizeof(tbuf));
    int tw = tbuf[0] ? textW(c, tbuf) : 0;  // font set below; recompute
    c.setFont(g_small);
    tw = tbuf[0] ? textW(c, tbuf) : 0;
    char ubuf[8];
    int uw = 0;
    if (r.unread > 0) {
      unsigned long u = r.unread > 999 ? 999 : r.unread;
      snprintf(ubuf, sizeof(ubuf), r.mention ? "@%lu" : "%lu", u);
      uw = textW(c, ubuf) + 10;
    }
    int right_w = (tbuf[0] ? tw + 6 : 0) + (r.unread ? uw + 6 : 0);
    int text_max = 236 - 22 - right_w;
    if (text_max < 40) text_max = 40;

    // Icon box.
    int bx = 4;
    int by = y + 4;
    c.fillRoundRect(bx, by, 14, 14, 3, sel ? t.bg : t.tab_bg);
    drawRowIcon(c, r.icon, bx, by, sel ? t.sel_text : t.text);

    // Title + preview.
    uint16_t tcol = sel ? t.sel_text : t.text;
    uint16_t dcol = sel ? t.sel_dim : t.text_dim;
    c.setFont(g_big);
    c.setTextColor(tcol);
    c.setTextDatum(textdatum_t::top_left);
    drawEllipsis(c, r.title, 22, y + 1, text_max);
    c.setFont(g_small);
    c.setTextColor(dcol);
    if (r.preview[0]) drawEllipsis(c, r.preview, 22, y + 14, text_max);

    // Relative time, then unread pill at the right edge.
    int rx = 236;
    if (tbuf[0]) {
      c.setTextDatum(textdatum_t::top_right);
      c.setTextColor(dcol);
      c.drawString(tbuf, rx, y + 7);
      rx -= tw + 6;
    }
    if (r.unread > 0) {
      c.setTextDatum(textdatum_t::top_left);
      c.fillRoundRect(rx - uw, y + 5, uw, 13, 6, r.mention ? t.warn : t.badge_bg);
      c.setTextColor(r.mention ? t.bg : t.badge_text);
      int pw = textW(c, ubuf);
      drawText(c, ubuf, rx - uw + (uw - pw) / 2, y + 7);
    }

    c.drawFastHLine(4, y + kLRowH - 1, 232, t.tab_bg);
  }
  c.setTextDatum(textdatum_t::top_left);
}


// ---------------------------------------------------------------------------
// Chat view: the tab row is hidden (the status bar shows the title). Messages
// run oldest to newest and end at the bottom of y 14..106. Incoming: a name
// line in the sender's color + time/hops, then a left bubble. Outgoing: a
// right bubble with the delivery mark.
// ---------------------------------------------------------------------------

constexpr int kChatTop = 15;

// path_len: 0xFF = direct route; otherwise the low 6 bits are the hop count
// and the top 2 bits the path hash size (1/2/3-byte mode), as in MeshCore.
void hopText(const model::Message& m, char* buf, size_t cap) {
  unsigned hops = m.path_len == 0xFF ? 0 : (m.path_len & 0x3F);
  if (hops == 0) snprintf(buf, cap, "direct");
  else snprintf(buf, cap, "%u hop%s", hops, hops == 1 ? "" : "s");
}

void clockText(uint32_t ts, char* buf, size_t cap) {
  if (ts < 1704067200u) {  // before 2024: the sender's clock was not set
    buf[0] = 0;
    return;
  }
  hhmm(ts, buf, cap);
}

const char* deliveryMark(const model::Message& m, uint16_t* col, const Theme& t) {
  switch (m.status) {
    case model::MsgStatus::Pending: *col = t.text_dim; return " ..";
    case model::MsgStatus::Sent: *col = t.text_dim; return " >";
    case model::MsgStatus::Delivered: *col = t.ok; return " ++";
    case model::MsgStatus::Failed: *col = t.err; return " !";
  }
  *col = t.text_dim;
  return "";
}

// Height in px of one message block, and its wrapped lines (big font).
int layoutMessage(M5Canvas& c, const model::Message& m, char lines[][kLineMax], int* nlines) {
  c.setFont(g_big);
  int lh = (int)c.fontHeight();
  int n = wrapPx(c, m.text, lines, 6, kLBubbleMaxW - 10);
  if (n < 1) n = 1;
  *nlines = n;
  c.setFont(g_small);
  int name_h = m.outgoing ? 0 : (int)c.fontHeight() + 1;
  return name_h + n * lh + 4 + 3;  // bubble padding + gap
}

void drawChatLarge(M5Canvas& c, const App& app, const Theme& t, int bottom) {
  size_t count = app.chatCount();
  if (count == 0) {
    c.setFont(g_small);
    c.setTextColor(t.text_dim);
    c.setTextDatum(textdatum_t::top_left);
    drawEllipsis(c, strings::chat_empty, 6, kChatTop + 30, 228);
    return;
  }
  size_t scroll = app.chatScroll();
  if (scroll >= count) scroll = count - 1;

  int y_bottom = bottom;
  char lines[6][kLineMax];
  for (size_t k = scroll + 1; k > 0;) {
    k--;
    const model::Message* m = app.chatMsg(k);
    if (!m) continue;
    int n = 0;
    int h = layoutMessage(c, *m, lines, &n);
    int y = y_bottom - h + 3;  // top of this block (the gap sits below it)
    if (y < kChatTop) break;   // older messages do not fit

    c.setFont(g_big);
    int lh = (int)c.fontHeight();
    int text_w = 0;
    for (int i = 0; i < n; i++) {
      int w = textW(c, lines[i]);
      if (w > text_w) text_w = w;
    }
    uint16_t mcol = t.text_dim;
    const char* mark = m->outgoing ? deliveryMark(*m, &mcol, t) : "";
    c.setFont(g_small);
    int mark_w = mark[0] ? textW(c, mark) : 0;
    int bw = text_w + 10 + mark_w;
    if (bw > kLBubbleMaxW) bw = kLBubbleMaxW;
    int bh = n * lh + 4;

    c.setTextDatum(textdatum_t::top_left);
    if (!m->outgoing) {
      // Name line: sender in its color, then "20:41 . 3 hops".
      c.setFont(g_small);
      const char* who = m->sender[0] ? m->sender : "?";
      c.setTextColor(senderColor(t, who));
      int nw = textW(c, who);
      if (nw > 150) nw = 150;
      drawEllipsis(c, who, 6, y, 150);
      char meta[24], clk[8], hops[12];
      clockText(m->timestamp, clk, sizeof(clk));
      hopText(*m, hops, sizeof(hops));
      const bool at_me = app.mentionsMe(*m);
      if (clk[0]) snprintf(meta, sizeof(meta), "%s%s . %s", at_me ? "@ " : "", clk, hops);
      else snprintf(meta, sizeof(meta), "%s%s", at_me ? "@ " : "", hops);
      c.setTextColor(at_me ? t.warn : t.text_dim);
      drawText(c, meta, 6 + nw + 6, y);
      y += (int)c.fontHeight() + 1;
      const bool me = app.mentionsMe(*m);
      c.fillRoundRect(4, y, bw, bh, 4, me ? t.sel_bg : t.bubble_in);
      if (me) {  // @mention of us: highlighted bubble with a bar on the left
        c.drawRoundRect(4, y, bw, bh, 4, t.warn);
        c.fillRect(4, y + 2, 3, bh - 4, t.warn);
      }
      c.setFont(g_big);
      c.setTextColor(me ? t.sel_text : t.text);
      for (int i = 0; i < n; i++) drawText(c, lines[i], 9, y + 2 + i * lh);
    } else {
      int bx = 236 - bw;
      c.fillRoundRect(bx, y, bw, bh, 4, t.bubble_out);
      c.setFont(g_big);
      c.setTextColor(t.text);
      for (int i = 0; i < n; i++) drawText(c, lines[i], bx + 5, y + 2 + i * lh);
      if (mark[0]) {  // after the last line
        int lx = bx + 5 + textW(c, lines[n - 1]);
        c.setFont(g_small);
        c.setTextColor(mcol);
        drawText(c, mark, lx, y + 2 + (n - 1) * lh + 2);
      }
    }
    y_bottom -= h;
  }
}

// Compose line y 107..120: "> " + tail of the draft + blinking cursor, and
// the character count on the right.
void drawCompose(M5Canvas& c, const App& app, const Theme& t) {
  c.fillRect(0, kLComposeTop, 240, kLHintTop - kLComposeTop, t.bg);
  c.drawFastHLine(0, kLComposeTop, 240, t.bar_bg);
  const char* d = app.draft();
  char cnt[12];
  snprintf(cnt, sizeof(cnt), "%u/%u", (unsigned)strlen(d), (unsigned)kDraftMax);
  c.setFont(g_small);
  int cw = textW(c, cnt);
  c.setTextColor(t.text_dim);
  c.setTextDatum(textdatum_t::top_left);
  drawText(c, cnt, 237 - cw, kLComposeTop + 3);

  c.setFont(g_big);
  int avail = 237 - cw - 6 - 4;
  // Show the tail of the draft that fits after "> ".
  const char* tail = d;
  char line[kDraftMax + 4];
  for (;;) {
    snprintf(line, sizeof(line), "> %s", tail);
    if (textW(c, line) + 8 <= avail || !*tail) break;
    { uint32_t cp_ = utf8::next(tail); if (utf8::isEmojiBase(cp_)) utf8::skipClusterTail(tail, cp_); }
  }
  c.setTextColor(t.text);
  drawText(c, line, 3, kLComposeTop + 1);
  if ((millis() / 500) % 2 == 0) {
    c.setTextColor(t.accent);
    drawText(c, "_", 3 + textW(c, line), kLComposeTop + 1);
  }
}

// Prompt line for the repeater console: like the chat compose line.
void drawConsolePrompt(M5Canvas& c, const App& app, const Theme& t) {
  c.fillRect(0, kLComposeTop, 240, kLHintTop - kLComposeTop, t.bg);
  c.drawFastHLine(0, kLComposeTop, 240, t.bar_bg);
  const char* d = app.consoleDraft();
  c.setFont(g_big);
  c.setTextDatum(textdatum_t::top_left);
  const char* tail = d;
  char line[App::kConsoleMax + 4];
  for (;;) {
    snprintf(line, sizeof(line), "$ %s", tail);
    if (textW(c, line) + 8 <= 234 || !*tail) break;
    { uint32_t cp_ = utf8::next(tail); if (utf8::isEmojiBase(cp_)) utf8::skipClusterTail(tail, cp_); }
  }
  c.setTextColor(t.accent);
  drawText(c, "$", 3, kLComposeTop + 1);
  c.setTextColor(t.text);
  drawText(c, line + 1, 3 + textW(c, "$"), kLComposeTop + 1);
  if ((millis() / 500) % 2 == 0) {
    c.setTextColor(t.accent);
    drawText(c, "_", 3 + textW(c, line), kLComposeTop + 1);
  }
}

// Repeater console log: commands ("> ...") in the accent color, replies in
// the text color, wrapped, newest at the bottom; scrolls by whole entries.
void drawConsole(M5Canvas& c, const App& app, const Theme& t, int bottom) {
  size_t count = app.consoleCount();
  c.setTextDatum(textdatum_t::top_left);
  int y_bottom = bottom;
  c.setFont(g_big);
  const int lh = (int)c.fontHeight();
  if (app.consolePending() && app.consoleScroll() + 1 >= count) {
    c.setTextColor(t.text_dim);
    drawText(c, strings::console_wait, 6, y_bottom - lh);
    y_bottom -= lh + 1;
  }
  if (count == 0) {
    c.setFont(g_small);
    c.setTextColor(t.text_dim);
    char lines[4][kLineMax];
    int n = 0;
    const char* p = strings::console_empty;
    while (*p && n < 4) {  // split on '\n'
      int k = 0;
      while (*p && *p != '\n' && k < kLineMax - 1) lines[n][k++] = *p++;
      lines[n][k] = 0;
      if (*p == '\n') p++;
      n++;
    }
    for (int i = 0; i < n; i++) drawText(c, lines[i], 6, kChatTop + 6 + i * ((int)c.fontHeight() + 2));
    return;
  }
  size_t scroll = app.consoleScroll();
  if (scroll >= count) scroll = count - 1;
  char lines[8][kLineMax];
  for (size_t k = scroll + 1; k > 0;) {
    k--;
    const char* text = app.consoleLine(k);
    const bool cmd = text[0] == '>' && text[1] == ' ';
    c.setFont(g_big);
    int n = wrapPx(c, text, lines, 8, 228);
    if (n < 1) n = 1;
    int h = n * lh + 2;
    int y = y_bottom - h;
    if (y < kChatTop) break;
    c.setTextColor(cmd ? t.accent : (text[0] == '!' ? t.warn : t.text));
    for (int i = 0; i < n; i++) drawText(c, lines[i], 6, y + i * lh);
    y_bottom = y;
  }
}

// ---------------------------------------------------------------------------
// Radar: north-up plot of nodes around our position (left), details (right).
// ---------------------------------------------------------------------------

constexpr int kRadarCx = 56;
constexpr int kRadarCy = 68;
constexpr int kRadarR = 50;

// "5m ago" / "3h ago" / "2d ago" from two unix times ("" when unknown).
void agoText(uint32_t now, uint32_t then, char* out, size_t cap) {
  if (!now || !then || then > now + 300) {
    out[0] = 0;
    return;
  }
  uint32_t d = now > then ? now - then : 0;
  if (d < 60) snprintf(out, cap, "heard just now");
  else if (d < 3600) snprintf(out, cap, "heard %lum ago", (unsigned long)(d / 60));
  else if (d < 86400) snprintf(out, cap, "heard %luh ago", (unsigned long)(d / 3600));
  else snprintf(out, cap, "heard %lud ago", (unsigned long)(d / 86400));
}

uint16_t radarColor(const Theme& t, uint8_t type, bool stale) {
  if (stale) return t.text_dim;
  switch (type) {
    case 2: return t.accent;     // repeater
    case 3: return t.warn;       // room
    case 4: return t.sender[3];  // sensor
    default: return t.ok;        // companion
  }
}

void drawRadarMark(M5Canvas& c, int x, int y, uint8_t type, uint16_t col, bool outside) {
  if (outside) {  // beyond the range: a hollow mark on the edge
    c.drawCircle(x, y, 2, col);
    return;
  }
  switch (type) {
    case 2: c.fillRect(x - 2, y - 2, 5, 5, col); break;                       // square
    case 3: c.fillTriangle(x, y - 3, x - 3, y + 2, x + 3, y + 2, col); break;  // triangle
    default: c.fillCircle(x, y, 2, col); break;                              // dot
  }
}

void drawRadar(M5Canvas& c, const App& app, const Theme& t) {
  c.setTextDatum(textdatum_t::top_left);
  int32_t olat, olon;
  bool from_gps;
  if (!app.radarOrigin(olat, olon, from_gps)) {
    c.setFont(g_small);
    c.setTextColor(t.text_dim);
    char line[64];
    const char* p = strings::radar_no_origin;
    int y = 30;
    while (*p) {
      int k = 0;
      while (*p && *p != '\n' && k < 63) line[k++] = *p++;
      line[k] = 0;
      if (*p == '\n') p++;
      drawText(c, line, 10, y);
      y += (int)c.fontHeight() + 3;
    }
    return;
  }

  // Scope: rings at half and full range, cross hairs, north tick.
  c.drawCircle(kRadarCx, kRadarCy, kRadarR, t.text_dim);
  c.drawCircle(kRadarCx, kRadarCy, kRadarR / 2, t.bar_bg);
  c.drawLine(kRadarCx - kRadarR, kRadarCy, kRadarCx + kRadarR, kRadarCy, t.bar_bg);
  c.drawLine(kRadarCx, kRadarCy - kRadarR, kRadarCx, kRadarCy + kRadarR, t.bar_bg);
  c.setFont(&fonts::Font0);
  c.setTextColor(t.text);
  drawText(c, "N", kRadarCx - 2, kRadarCy - kRadarR - 1 < 15 ? 15 : kRadarCy - kRadarR - 1);

  const float range = app.radarRange();
  const uint32_t now = app.nowUtc();
  const size_t n = app.radarCount();
  const size_t sel = app.radarSelected();
  int sel_x = kRadarCx, sel_y = kRadarCy;
  // Draw far to near so the nearest nodes end up on top; the selected one last.
  for (size_t k = n; k-- > 0;) {
    const App::RadarTarget& tg = app.radarTarget(k);
    const model::Contact& ct = app.store().contact(tg.contact);
    float rp = range > 0 ? tg.dist_m / range * kRadarR : 0;
    const bool outside = rp > kRadarR;
    if (outside) rp = kRadarR;
    const float a = tg.bearing * 3.14159265f / 180.0f;
    const int x = kRadarCx + (int)lroundf(rp * sinf(a));
    const int y = kRadarCy - (int)lroundf(rp * cosf(a));
    const bool stale = now && ct.last_advert && now > ct.last_advert + 86400;
    if (k == sel) {
      sel_x = x;
      sel_y = y;
      continue;
    }
    drawRadarMark(c, x, y, ct.type, radarColor(t, ct.type, stale), outside);
  }
  // You: a small cross in the middle.
  c.drawLine(kRadarCx - 3, kRadarCy, kRadarCx + 3, kRadarCy, t.text);
  c.drawLine(kRadarCx, kRadarCy - 3, kRadarCx, kRadarCy + 3, t.text);

  // Right panel.
  const int px = 112, pw = 126;
  c.setFont(g_small);
  const int sh = (int)c.fontHeight() + 1;
  char buf[48], d[16], ago[24];
  int y = 17;
  if (n == 0) {
    c.setTextColor(t.text_dim);
    const char* p = strings::radar_no_nodes;
    while (*p) {
      int k = 0;
      while (*p && *p != '\n' && k < 47) buf[k++] = *p++;
      buf[k] = 0;
      if (*p == '\n') p++;
      drawText(c, buf, px, y);
      y += sh;
    }
  } else {
    const App::RadarTarget& tg = app.radarTarget(sel);
    const model::Contact& ct = app.store().contact(tg.contact);
    const bool stale = now && ct.last_advert && now > ct.last_advert + 86400;
    float rp = range > 0 ? tg.dist_m / range * kRadarR : 0;
    // Selected: a line from you and a ring around it.
    c.drawLine(kRadarCx, kRadarCy, sel_x, sel_y, t.sel_dim);
    drawRadarMark(c, sel_x, sel_y, ct.type, radarColor(t, ct.type, stale), rp > kRadarR);
    c.drawCircle(sel_x, sel_y, 5, t.text);

    c.setFont(g_big);
    c.setTextColor(t.text);
    drawEllipsis(c, ct.name, px, y, pw);
    y += (int)c.fontHeight() + 1;
    c.setFont(g_small);
    const char* type = ct.type == 2 ? strings::type_repeater
                       : ct.type == 3 ? strings::type_room
                       : ct.type == 4 ? strings::type_sensor
                                      : strings::type_companion;
    const uint8_t hops = ct.out_path_len & 0x3F;
    if (ct.out_path_len == 0xFF) snprintf(buf, sizeof(buf), "%s", type);
    else snprintf(buf, sizeof(buf), "%s, %u hop%s", type, (unsigned)hops, hops == 1 ? "" : "s");
    c.setTextColor(radarColor(t, ct.type, false));
    drawEllipsis(c, buf, px, y, pw);
    y += sh;
    geo::formatDistance(tg.dist_m, app.metric(), d, sizeof(d));
    snprintf(buf, sizeof(buf), "%s %s %d", d, geo::compass16(tg.bearing), (int)lroundf(tg.bearing) % 360);
    c.setTextColor(t.text);
    drawEllipsis(c, buf, px, y, pw);
    y += sh;
    agoText(now, ct.last_advert, ago, sizeof(ago));
    if (ago[0]) {
      c.setTextColor(stale ? t.warn : t.text_dim);
      drawEllipsis(c, ago, px, y, pw);
      y += sh;
    }
  }
  // Footer: range, count/filter, source.
  c.setFont(g_small);
  c.setTextColor(t.text_dim);
  int fy = 120 - 3 * sh;
  geo::formatDistance(range, app.metric(), d, sizeof(d));
  snprintf(buf, sizeof(buf), "Ring %s%s", d, app.radarAuto() ? " (auto)" : "");
  drawEllipsis(c, buf, px, fy, pw);
  fy += sh;
  if (n) snprintf(buf, sizeof(buf), "%u/%u  %s", (unsigned)(sel + 1), (unsigned)n,
                  strings::radar_filter_names[app.radarFilter()]);
  else snprintf(buf, sizeof(buf), "0  %s", strings::radar_filter_names[app.radarFilter()]);
  drawEllipsis(c, buf, px, fy, pw);
  fy += sh;
  snprintf(buf, sizeof(buf), "From %s", from_gps ? strings::radar_src_gps : strings::radar_src_advert);
  drawEllipsis(c, buf, px, fy, pw);
}

// One status line just above the hint bar (y 107..120).
void drawStatusLine(M5Canvas& c, const App& app, const Theme& t, int x, int max_w, int y) {
  if (!app.status()[0]) return;
  c.setFont(g_small);
  c.setTextColor(t.warn);
  c.setTextDatum(textdatum_t::top_left);
  drawEllipsis(c, app.status(), x, y, max_w);
}

// ---------------------------------------------------------------------------
// Overlays: they own the content area y 28..120.
// ---------------------------------------------------------------------------

constexpr int kOvTop = 28;
constexpr int kOvBottom = 120;
constexpr int kBoxX = 16;
constexpr int kBoxW = 208;

void drawMenu(M5Canvas& c, const App& app, const Theme& t) {
  // Up to 3 rows show; longer menus scroll with the selection.
  const size_t total = app.menuCount();
  size_t count = total > 3 ? 3 : total;
  const size_t sel_all = app.menuIndex();
  const size_t first = sel_all >= count ? sel_all - (count - 1) : 0;
  c.setFont(g_big);
  int lh = (int)c.fontHeight() + 3;
  int box_h = 8 + ((int)count + 1) * lh;
  if (box_h > kOvBottom - kOvTop) box_h = kOvBottom - kOvTop;
  c.fillRoundRect(kBoxX, kOvTop, kBoxW, box_h, 4, t.bg);
  c.drawRoundRect(kBoxX, kOvTop, kBoxW, box_h, 4, t.text_dim);
  c.setTextDatum(textdatum_t::top_left);
  c.setTextColor(t.accent);
  drawEllipsis(c, app.menuTitle(), kBoxX + 6, kOvTop + 4, kBoxW - 12);
  for (size_t i = 0; i < count; i++) {
    int y = kOvTop + 4 + (int)(i + 1) * lh;
    bool on = first + i == sel_all;
    if (on) c.fillRect(kBoxX + 2, y - 1, kBoxW - 4, lh, t.sel_bg);
    c.setTextColor(on ? t.sel_text : t.text);
    drawEllipsis(c, app.menuItem(first + i), kBoxX + 8, y, kBoxW - 16);
  }
  if (total > count) {  // a small arrow on the side for "more"
    const int ax = kBoxX + kBoxW - 9;
    if (first > 0) c.fillTriangle(ax, kOvTop + 4 + lh + 4, ax - 3, kOvTop + 4 + lh + 8, ax + 3, kOvTop + 4 + lh + 8, t.text_dim);
    if (first + count < total) {
      const int by = kOvTop + 4 + (int)count * lh + lh - 6;
      c.fillTriangle(ax, by + 4, ax - 3, by, ax + 3, by, t.text_dim);
    }
  }
}

void drawInput(M5Canvas& c, const App& app, const Theme& t) {
  c.fillRect(0, kOvTop, 240, kOvBottom - kOvTop + 1, t.bg);
  c.setTextDatum(textdatum_t::top_left);
  c.setFont(g_small);
  c.setTextColor(t.accent);
  drawEllipsis(c, app.inputPrompt(), 4, kOvTop + 2, 232);
  int top = kOvTop + 4 + (int)c.fontHeight();
  c.setFont(g_big);
  int lh = (int)c.fontHeight();
  char lines[8][kLineMax];
  int n = wrapPx(c, app.inputText(), lines, 8, 226);
  int fit = (kOvBottom - top) / lh;
  int first = n > fit ? n - fit : 0;
  c.setTextColor(t.text);
  int y = top;
  for (int i = first; i < n; i++, y += lh) drawText(c, lines[i], 4, y);
  if ((millis() / 500) % 2 == 0) {
    int last = n > 0 ? n - 1 : 0;
    int cx = 4 + (n > 0 ? textW(c, lines[last]) : 0);
    int cy = n > 0 ? y - lh : top;
    if (cx > 230) cx = 230;
    c.setTextColor(t.accent);
    drawText(c, "_", cx, cy);
  }
}

void drawConfirm(M5Canvas& c, const App& app, const Theme& t) {
  c.setFont(g_big);
  int lh = (int)c.fontHeight() + 2;
  char lines[5][kLineMax];
  int n = wrapPx(c, app.confirmText(), lines, 5, kBoxW - 16);
  int box_h = 10 + n * lh;
  int avail = kOvBottom - kOvTop;
  if (box_h > avail) box_h = avail;
  int box_y = kOvTop + (avail - box_h) / 2;
  c.fillRoundRect(kBoxX, box_y, kBoxW, box_h, 4, t.bg);
  c.drawRoundRect(kBoxX, box_y, kBoxW, box_h, 4, t.warn);
  c.setTextDatum(textdatum_t::top_left);
  c.setTextColor(t.text);
  for (int i = 0; i < n; i++) drawText(c, lines[i], kBoxX + 8, box_y + 5 + i * lh);
}

void drawShare(M5Canvas& c, const App& app, const Theme& t) {
  c.fillRect(0, 14, 240, kLHintTop - 14, t.bg);
  c.qrcode(app.shareText(), 2, 16, 102);  // M5GFX picks the QR version
  c.setTextDatum(textdatum_t::top_left);
  c.setFont(g_big);
  c.setTextColor(t.accent);
  drawEllipsis(c, app.shareName(), 110, 18, 126);
  c.setFont(g_small);
  c.setTextColor(t.text);
  drawText(c, strings::share_scan_1, 110, 36);
  drawText(c, strings::share_scan_2, 110, 47);
  c.setTextColor(t.text_dim);
  char lines[6][kLineMax];
  int n = wrapPx(c, app.shareText(), lines, 6, 126);
  int lh = (int)c.fontHeight();
  int y = 62;
  for (int i = 0; i < n && y + lh <= 106; i++, y += lh) drawText(c, lines[i], 110, y);
}

void drawHelp(M5Canvas& c, const App& app, const Theme& t) {
  const char* h = app.helpText();
  c.setFont(g_small);
  int lh = (int)c.fontHeight() + 1;
  int lines = 1;
  for (const char* p = h; *p; p++)
    if (*p == '\n') lines++;
  int box_h = lines * lh + 8;
  int top = 16;
  if (box_h > kLHintTop - 2 - top) box_h = kLHintTop - 2 - top;
  c.fillRoundRect(4, top, 232, box_h, 4, t.bg);
  c.drawRoundRect(4, top, 232, box_h, 4, t.accent);
  c.setTextDatum(textdatum_t::top_left);
  c.setTextColor(t.text);
  int y = top + 4;
  const char* p = h;
  while (*p && y + lh <= top + box_h) {
    const char* nl = p;
    while (*nl && *nl != '\n') nl++;
    char buf[kLineMax];
    int len = (int)(nl - p);
    if (len > kLineMax - 1) len = kLineMax - 1;
    memcpy(buf, p, len);
    buf[len] = 0;
    drawEllipsis(c, buf, 10, y, 220);
    y += lh;
    p = *nl ? nl + 1 : nl;
  }
}

// Custom color editor: role list with a swatch of each color on the left,
// a small live preview on the right, and the 16-color palette at the bottom
// with the current color marked.
void drawColorEdit(M5Canvas& c, const App& app, const DisplaySettings& ds) {
  const Theme& t = ds.custom;  // the editor always shows the Custom theme
  Theme& tm = const_cast<Theme&>(t);
  c.fillRect(0, 14, 240, kLHintTop - 14, t.bg);
  c.setTextDatum(textdatum_t::top_left);
  c.setFont(g_small);
  int lh = (int)c.fontHeight() + 3;
  int rows = (100 - 16) / lh;  // y 16..100 for the role list
  int cur = app.editRole();
  int first = cur - rows / 2;
  if (first < 0) first = 0;
  if (first > roleCount() - rows) first = roleCount() - rows;
  if (first < 0) first = 0;
  for (int i = first; i < roleCount() && i < first + rows; i++) {
    int y = 16 + (i - first) * lh;
    bool sel = i == cur;
    if (sel) c.fillRect(0, y - 1, 130, lh, t.sel_bg);
    c.fillRect(4, y + 1, 12, lh - 5, role(tm, i));
    c.drawRect(4, y + 1, 12, lh - 5, t.text_dim);
    c.setTextColor(sel ? t.sel_text : t.text);
    drawEllipsis(c, roleName(i), 20, y, 108);
  }
  // Live preview on the right: a bar, a selected row and two bubbles.
  int px = 136;
  c.fillRect(px, 16, 100, 12, t.bar_bg);
  c.setTextColor(t.bar_text);
  drawText(c, "Bar", px + 3, 17);
  c.fillRect(px, 30, 100, 14, t.sel_bg);
  c.setTextColor(t.sel_text);
  drawText(c, "Selected", px + 3, 32);
  c.setTextColor(t.text);
  drawText(c, "Text", px + 3, 47);
  c.setTextColor(t.text_dim);
  drawText(c, "Dim", px + 50, 47);
  c.fillRoundRect(px, 60, 70, 13, 4, t.bubble_in);
  c.setTextColor(t.sender[0]);
  drawText(c, "Alice", px + 4, 62);
  c.fillRoundRect(px + 30, 76, 70, 13, 4, t.bubble_out);
  c.setTextColor(t.text);
  drawText(c, "You", px + 34, 78);
  c.fillRoundRect(px + 76, 60, 22, 13, 6, t.badge_bg);
  c.setTextColor(t.badge_text);
  drawText(c, "3", px + 84, 62);
  // Palette strip.
  uint16_t now = role(tm, cur);
  int sw = 240 / paletteCount();
  for (int i = 0; i < paletteCount(); i++) {
    int x = i * sw;
    c.fillRect(x + 1, 104, sw - 2, 14, kPalette[i]);
    if (kPalette[i] == now) {
      c.drawRect(x, 103, sw, 16, t.accent);
      c.drawRect(x + 1, 104, sw - 2, 14, t.bg);
    }
  }
}

// ---------------------------------------------------------------------------
// Emoji picker: group name on top, a grid of 13 x 4 cells (18 px), and the
// field being typed into on the bottom line. The "@" group lists names.
// ---------------------------------------------------------------------------

constexpr int kPickTop = 30;
constexpr int kPickCell = 18;
constexpr int kPickRows = 4;

void drawPicker(M5Canvas& c, const App& app, const Theme& t) {
  const size_t g = app.pickerGroup();
  const size_t gn = app.pickerGroupCount();
  const size_t n = app.pickerItemCount(g);
  const size_t pos = app.pickerPos();
  c.setTextDatum(textdatum_t::top_left);

  // Group bar: "< Smileys >" and "3/10".
  c.fillRect(0, 15, 240, 13, t.tab_bg);
  c.setFont(g_small);
  char head[40];
  snprintf(head, sizeof(head), "< %s >", app.pickerGroupName(g));
  c.setTextColor(t.tab_on_text);
  drawText(c, head, 4, 16);
  snprintf(head, sizeof(head), "%u/%u", (unsigned)(g + 1), (unsigned)gn);
  c.setTextColor(t.text_dim);
  drawText(c, head, 236 - textW(c, head), 16);

  if (app.pickerIsMentions(g)) {
    c.setFont(g_big);
    const int lh = (int)c.fontHeight() + 3;
    const int rows = (kLComposeTop - 2 - kPickTop) / lh;
    size_t top = pos >= (size_t)rows ? pos - rows + 1 : 0;
    for (int r = 0; r < rows && top + r < n; r++) {
      const size_t i = top + r;
      const int y = kPickTop + r * lh;
      if (i == pos) c.fillRoundRect(2, y - 1, 236, lh, 3, t.sel_bg);
      char line[48];
      snprintf(line, sizeof(line), "@[%s]", app.pickerName(i));
      c.setTextColor(i == pos ? t.sel_text : senderColor(t, app.pickerName(i)));
      drawEllipsis(c, line, 6, y + 1, 228);
    }
  } else {
    const size_t cols = App::kEmojiCols;
    const size_t sel_row = pos / cols;
    size_t top = sel_row >= (size_t)kPickRows ? sel_row - kPickRows + 1 : 0;
    for (int r = 0; r < kPickRows; r++) {
      for (size_t col = 0; col < cols; col++) {
        const size_t i = (top + r) * cols + col;
        if (i >= n) break;
        const int x = 3 + (int)col * kPickCell;
        const int y = kPickTop + r * kPickCell;
        if (i == pos) c.fillRoundRect(x, y, kPickCell, kPickCell, 3, t.sel_bg);
        const uint16_t* bmp = emoji::find(app.pickerEmoji(g, i));
        if (bmp) drawEmoji(c, bmp, x + 2, y + 2, emoji::kSize);
      }
    }
    if (n == 0) {
      c.setFont(g_small);
      c.setTextColor(t.text_dim);
      drawText(c, "-", 8, kPickTop + 4);
    }
    // Scroll hint: more rows below/above.
    const size_t total_rows = (n + cols - 1) / cols;
    if (top > 0) c.fillTriangle(236, kPickTop - 1, 233, kPickTop + 3, 239, kPickTop + 3, t.text_dim);
    if (top + kPickRows < total_rows) {
      const int yb = kPickTop + kPickRows * kPickCell;
      c.fillTriangle(236, yb + 1, 233, yb - 3, 239, yb - 3, t.text_dim);
    }
  }

  // The field being typed into (tail that fits).
  c.fillRect(0, kLComposeTop, 240, kLHintTop - kLComposeTop, t.bg);
  c.drawFastHLine(0, kLComposeTop, 240, t.bar_bg);
  c.setFont(g_big);
  const char* tail = app.pickerField();
  while (*tail && textW(c, tail) + 12 > 234) {
    uint32_t cp_ = utf8::next(tail);
    if (utf8::isEmojiBase(cp_)) utf8::skipClusterTail(tail, cp_);
  }
  c.setTextColor(t.text);
  drawText(c, tail, 3, kLComposeTop + 1);
  c.setTextColor(t.accent);
  drawText(c, "_", 3 + textW(c, tail), kLComposeTop + 1);
  if (app.status()[0]) drawStatusLine(c, app, t, 120, 116, 16);
}

// ---------------------------------------------------------------------------
// First-run setup wizard: progress dots, a title, a short body, and either
// choices, the name field, or (on Welcome) the logo.
// ---------------------------------------------------------------------------

void drawWizard(M5Canvas& c, const App& app, const Theme& t) {
  constexpr uint16_t kFoxOrange = rgb565(255, 133, 26);
  const App::WizStep step = app.wizardStep();
  c.setTextDatum(textdatum_t::top_left);

  // Progress dots under the status bar.
  const size_t n = app.wizardCount();
  const int dx = 10, x0 = 120 - (int)(n - 1) * dx / 2;
  for (size_t i = 0; i < n; i++) {
    const int x = x0 + (int)i * dx;
    if (i == app.wizardIndex()) c.fillCircle(x, 20, 3, kFoxOrange);
    else c.fillCircle(x, 20, 2, i < app.wizardIndex() ? t.text_dim : t.tab_bg);
  }

  const char* title = "";
  const char* body = "";
  switch (step) {
    case App::WzWelcome: title = strings::wiz_welcome_title; body = strings::wiz_welcome_body; break;
    case App::WzName: title = strings::wiz_name_title; body = strings::wiz_name_body; break;
    case App::WzRadio: title = strings::wiz_radio_title; body = strings::wiz_radio_body; break;
    case App::WzTime: title = strings::wiz_time_title; body = strings::wiz_time_body; break;
    case App::WzTransmit: title = strings::wiz_tx_title; body = strings::wiz_tx_body; break;
    case App::WzTutKeys: title = strings::wiz_keys_title; body = strings::wiz_keys_body; break;
    case App::WzTutChats: title = strings::wiz_chats_title; body = strings::wiz_chats_body; break;
    case App::WzTutMore: title = strings::wiz_more_title; body = strings::wiz_more_body; break;
    case App::WzDone: title = strings::wiz_done_title; body = strings::wiz_done_body; break;
  }

  int x = 8;
  if (step == App::WzWelcome || step == App::WzDone) {  // small logo on the left
    const int lx = 6, ly = 32, sz = 48;
    for (int y = 0; y < sz; y++)
      for (int xx = 0; xx < sz; xx++) {
        const uint16_t v = logo::kPixels[(y * logo::kSize / sz) * logo::kSize + xx * logo::kSize / sz];
        if (v) c.drawPixel(lx + xx, ly + y, v);
      }
    x = 60;
  }
  c.setFont(g_big);
  c.setTextColor(kFoxOrange);
  drawEllipsis(c, title, x, 27, 236 - x);
  int y = 27 + (int)c.fontHeight() + 3;

  // Body: '\n' separates lines; each line is wrapped to the width.
  c.setFont(g_small);
  c.setTextColor(t.text);
  const int lh = (int)c.fontHeight() + 1;
  char line[96];
  const char* p = body;
  while (*p && y < kLHintTop - lh) {
    size_t k = 0;
    while (*p && *p != '\n' && k + 1 < sizeof(line)) line[k++] = *p++;
    line[k] = 0;
    if (*p == '\n') p++;
    char wrapped[3][kLineMax];
    int nl = k ? wrapPx(c, line, wrapped, 3, 236 - x) : 1;
    if (!k) wrapped[0][0] = 0;
    for (int i = 0; i < nl && y < kLHintTop - lh; i++, y += lh) drawText(c, wrapped[i], x, y);
  }

  if (step == App::WzName) {  // the name field
    const int fy = 86;
    c.fillRoundRect(8, fy, 224, 18, 4, t.tab_bg);
    c.drawRoundRect(8, fy, 224, 18, 4, kFoxOrange);
    c.setFont(g_big);
    c.setTextColor(t.text);
    const char* nm = app.wizardName();
    drawText(c, nm, 13, fy + 3);
    if ((millis() / 500) % 2 == 0) {
      c.setTextColor(kFoxOrange);
      drawText(c, "_", 13 + textW(c, nm), fy + 3);
    }
  }

  const size_t nopt = app.wizardOptionCount();
  if (nopt) {  // choices, highlighted like a menu
    c.setFont(g_big);
    const int oh = (int)c.fontHeight() + 4;
    int oy = kLHintTop - 2 - (int)nopt * oh;
    for (size_t i = 0; i < nopt; i++, oy += oh) {
      const bool sel = i == app.wizardOption();
      if (sel) c.fillRoundRect(6, oy - 1, 228, oh - 1, 4, t.sel_bg);
      c.setTextColor(sel ? t.sel_text : t.text);
      drawText(c, sel ? ">" : " ", 10, oy + 1);
      drawText(c, app.wizardOptionText(i), 22, oy + 1);
    }
  }
  if (app.status()[0]) drawStatusLine(c, app, t, 8, 224, kLComposeTop + 2);
}

}  // namespace


// ---------------------------------------------------------------------------
// MeshFox companion: 80x80 sprites (src/ui/fox_data.cpp), a little motion,
// and props drawn in code (bowl, z's, !, hearts). Poses follow the mood and
// the pat / eat animations.
// ---------------------------------------------------------------------------

constexpr uint16_t kFoxCream = 0xFF9A;

enum class FoxPose : uint8_t { Idle, Happy, Bored, Sad, Hungry, Sleep, Excited, Eat };

FoxPose foxPose(const App& app) {
  switch (app.foxAction()) {
    case App::FoxAction::Pat: return FoxPose::Happy;
    case App::FoxAction::Eat: return FoxPose::Eat;
    default: break;
  }
  switch (app.foxMood()) {
    case pet::Mood::Happy: return FoxPose::Idle;
    case pet::Mood::Content: return FoxPose::Idle;
    case pet::Mood::Bored: return FoxPose::Bored;
    case pet::Mood::Sad: return FoxPose::Sad;
    case pet::Mood::Hungry: return FoxPose::Hungry;
    case pet::Mood::Sleepy: return FoxPose::Sleep;
    case pet::Mood::Excited: return FoxPose::Excited;
  }
  return FoxPose::Idle;
}

void drawSprite(M5Canvas& c, const uint16_t* bmp, int x, int y) {
  for (int j = 0; j < fox::kSize; j++)
    for (int i = 0; i < fox::kSize; i++) {
      const uint16_t v = bmp[j * fox::kSize + i];
      if (v) c.drawPixel(x + i, y + j, v);
    }
}

void drawBowl(M5Canvas& c, int x, int y, bool full) {
  c.fillEllipse(x + 9, y + 6, 10, 4, 0x8A22);
  c.fillRect(x, y + 1, 19, 5, 0x8A22);
  c.drawFastHLine(x, y + 1, 19, 0xA36A);
  if (full) c.fillEllipse(x + 9, y + 1, 8, 2, 0xC4A6);
}

// The fox sprite with its feet at (cx, floor_y). frame counts up 4x a second.
void drawFox(M5Canvas& c, int cx, int floor_y, FoxPose pose, uint32_t frame) {
  fox::Sprite spr = fox::Idle;
  int dy = 0;
  switch (pose) {
    case FoxPose::Idle:
      spr = (frame % 14 == 0) ? fox::Blink : fox::Idle;  // blinks every few seconds
      dy = ((frame / 2) & 1) ? 1 : 0;                      // slow breathing
      break;
    case FoxPose::Happy: spr = fox::Happy; dy = (frame & 1) ? -4 : 0; break;
    case FoxPose::Bored: spr = fox::Bored; break;
    case FoxPose::Sad: spr = fox::Sad; break;
    case FoxPose::Hungry: spr = fox::Sad; break;
    case FoxPose::Sleep: spr = fox::Sleep; dy = ((frame / 3) & 1) ? 1 : 0; break;
    case FoxPose::Excited: spr = fox::Excited; dy = (frame & 1) ? -3 : 0; break;
    case FoxPose::Eat: spr = (frame & 1) ? fox::Happy : fox::Blink; break;
  }
  const int x = cx - fox::kSize / 2, y = floor_y - fox::kSize + dy;
  drawSprite(c, fox::kSprites[spr], x, y);
  // Props.
  if (pose == FoxPose::Hungry || pose == FoxPose::Eat) drawBowl(c, x - 14, floor_y - 7, pose == FoxPose::Eat);
  c.setFont(g_small);
  c.setTextColor(kFoxCream);
  if (pose == FoxPose::Sleep) {
    const int zx = x + 56 + (int)(frame % 4) * 2, zy = y + 8 - (int)(frame % 4) * 3;
    c.drawString("z", zx, zy);
    if (frame % 4 >= 2) c.drawString("Z", zx + 7, zy - 8);
  }
  if (pose == FoxPose::Excited) {
    c.setTextColor(0xFFE0);
    c.drawString("!", x + 62, y + 2);
  }
  if (pose == FoxPose::Happy && (frame & 1)) {  // little hearts
    c.fillCircle(x + 8, y + 14, 2, 0xF8B2);
    c.fillCircle(x + 70, y + 10, 2, 0xF8B2);
  }
}

void drawBar(M5Canvas& c, int x, int y, int w, int h, int pct, uint16_t fg, uint16_t frame_col) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  c.drawRect(x, y, w, h, frame_col);
  c.fillRect(x + 1, y + 1, (w - 2) * pct / 100, h - 2, fg);
}

void drawFoxScreen(M5Canvas& c, const App& app, const StatusInfo& s, const Theme& t) {
  const pet::Pet* p = app.petPtr();
  if (!p) return;
  const uint32_t frame = s.now_ms / 250;
  drawFox(c, 58, 116, foxPose(app), frame);
  const int x = 118;
  c.setFont(g_big);
  c.setTextColor(t.accent);
  c.drawString(strings::fox_title, x, 20);
  c.setFont(g_small);
  c.setTextColor(t.text);
  char buf[40];
  if (app.foxStats()) {
    const pet::Stats& st = p->stats();
    const uint32_t now = app.petNow();
    const char* fmt[6] = {"Days together: %lu", "Messages sent: %lu", "Messages heard: %lu",
                          "Nodes met: %lu", "Pats: %lu", "Meals: %lu"};
    const unsigned long v[6] = {(unsigned long)p->daysTogether(now), (unsigned long)st.msgs_sent,
                                (unsigned long)st.msgs_recv, (unsigned long)st.nodes_met,
                                (unsigned long)st.pats, (unsigned long)st.feeds};
    for (int i = 0; i < 6; i++) {
      if (i == 5 && !p->food_enabled) break;
      snprintf(buf, sizeof(buf), fmt[i], v[i]);
      c.drawString(buf, x, 38 + i * 13);
    }
  } else {
    snprintf(buf, sizeof(buf), strings::fox_lvl_fmt, p->level());
    c.drawString(buf, x, 38);
    c.setTextColor(t.accent);
    c.drawString(pet::moodName(app.foxMood()), x + 60, 38);
    c.setTextColor(t.text_dim);
    const uint32_t a = p->xpLevelStart(), b = p->xpLevelNext(), xp = p->stats().xp;
    if (b > a) snprintf(buf, sizeof(buf), strings::fox_xp_fmt, (unsigned long)xp, (unsigned long)b);
    else snprintf(buf, sizeof(buf), strings::fox_xp_max_fmt, (unsigned long)xp);
    c.drawString(buf, x, 54);
    drawBar(c, x, 67, 114, 6, b > a ? (int)((xp - a) * 100 / (b - a)) : 100, t.accent, t.text_dim);
    c.setTextColor(t.text);
    c.drawString(strings::fox_fun, x, 80);
    drawBar(c, x + 34, 82, 80, 6, p->stats().fun, t.ok, t.text_dim);
    if (p->food_enabled) {
      c.drawString(strings::fox_food, x, 94);
      drawBar(c, x + 34, 96, 80, 6, p->stats().food, p->stats().food < 25 ? t.warn : t.ok, t.text_dim);
    }
  }
}

// Idle screen: the fox in the middle, the time on top, unread news below.
void drawFoxIdle(M5Canvas& c, const App& app, const StatusInfo& s, const Theme& t) {
  c.fillSprite(t.bg);
  const uint32_t frame = s.now_ms / 250;
  if (app.petPtr()) drawFox(c, 120, 106, foxPose(app), frame);
  c.setFont(g_big);
  c.setTextColor(t.text_dim);
  c.setTextDatum(textdatum_t::top_center);
  if (s.now_unix) {
    char tbuf[16];
    hhmm(s.now_unix, tbuf, sizeof(tbuf));
    c.drawString(tbuf, 120, 2);
  }
  if (s.unread_total) {
    char buf[32];
    snprintf(buf, sizeof(buf), strings::fox_new_msgs_fmt, (unsigned long)s.unread_total, s.unread_total == 1 ? "" : "s");
    c.setTextColor(t.accent);
    c.drawString(buf, 120, kLHintTop - 12);
  }
  c.setTextDatum(textdatum_t::top_left);
}

void renderApp(M5Canvas& c, const App& app, const StatusInfo& s, const DisplaySettings& ds) {
  const Theme& t = activeTheme(ds);
  g_utc_off = s.utc_offset_s;
  g_hour24 = s.hour24;
  // Large: smooth DejaVu fonts. Compact: the 6x8 bitmap font for everything,
  // same layout, so more text fits on each line.
  if (ds.text_size == 1) {
    g_big = &fonts::Font0;
    g_small = &fonts::Font0;
  } else {
    g_big = &fonts::DejaVu12;
    g_small = &fonts::DejaVu9;
  }
  c.fillSprite(t.bg);
  c.setTextDatum(textdatum_t::top_left);

  if (app.foxIdle()) {
    drawFoxIdle(c, app, s, t);
    drawHintLarge(c, app, t);
    c.setFont(&fonts::Font0);
    return;
  }
  const bool fox = app.inFox() && app.mode() == Mode::Normal;
  const bool chat = app.inChat() && app.mode() == Mode::Normal;
  const bool console = app.inConsole() && app.mode() == Mode::Normal;
  const bool radar = app.inRadar() && app.mode() == Mode::Normal;
  drawStatusLarge(c, s, t, app.mode() == Mode::Wizard ? strings::wiz_header : chat ? app.chatTitle() : console ? app.repeaterName() : radar ? strings::radar_title : fox ? strings::fox_title : strings::app_title);
  const bool compose = chat && (app.typing() || app.draft()[0] != 0);

  switch (app.mode()) {
    case Mode::Normal:
      if (fox) {
        drawFoxScreen(c, app, s, t);
        if (app.status()[0]) drawStatusLine(c, app, t, 118, 118, kLComposeTop + 2);
        break;
      }
      if (radar) {
        drawRadar(c, app, t);
        if (app.status()[0]) drawStatusLine(c, app, t, 112, 126, kLComposeTop + 2);
        break;
      }
      if (console) {
        drawConsole(c, app, t, kLComposeTop - 2);
        drawConsolePrompt(c, app, t);
        if (app.status()[0]) {
          c.fillRect(0, kLComposeTop - 13, 240, 12, t.bg);
          drawStatusLine(c, app, t, 4, 232, kLComposeTop - 12);
        }
        break;
      }
      if (chat) {
        drawChatLarge(c, app, t, compose || app.status()[0] ? kLComposeTop - 1 : kLHintTop - 1);
      } else {
        drawTabsLarge(c, app, t);
        drawListLarge(c, app, s, t);
      }
      if (compose) drawCompose(c, app, t);
      else if (app.status()[0]) {
        c.fillRect(0, kLComposeTop, 240, kLHintTop - kLComposeTop, t.bg);
        drawStatusLine(c, app, t, 4, 232, kLComposeTop + 2);
      }
      break;
    case Mode::Menu:
      drawTabsLarge(c, app, t);
      drawListLarge(c, app, s, t);
      drawMenu(c, app, t);
      drawStatusLine(c, app, t, 4, 232, kLComposeTop + 2);
      break;
    case Mode::Input:
      drawTabsLarge(c, app, t);
      drawInput(c, app, t);
      break;
    case Mode::Confirm:
      drawTabsLarge(c, app, t);
      drawListLarge(c, app, s, t);
      drawConfirm(c, app, t);
      break;
    case Mode::ColorEdit:
      drawColorEdit(c, app, ds);
      break;
    case Mode::Emoji:
      drawPicker(c, app, t);
      break;
    case Mode::Wizard:
      drawWizard(c, app, t);
      break;
    case Mode::Share:
      drawShare(c, app, t);
      drawStatusLine(c, app, t, 110, 126, 108);  // right column: keep the QR clear
      break;
  }

  drawHintLarge(c, app, t);
  if (app.helpVisible()) drawHelp(c, app, t);

  c.setFont(&fonts::Font0);
  c.setTextDatum(textdatum_t::top_left);
}

void renderSplash(M5Canvas& c, const DisplaySettings& ds, const char* status) {
  const Theme& t = activeTheme(ds);
  constexpr uint16_t kFoxOrange = rgb565(255, 133, 26);
  c.fillSprite(t.bg);
  c.setTextDatum(textdatum_t::top_left);

  // Logo on the left, vertically centered.
  const int lx = 14, ly = (135 - logo::kSize) / 2;
  for (int y = 0; y < logo::kSize; y++)
    for (int x = 0; x < logo::kSize; x++) {
      const uint16_t v = logo::kPixels[y * logo::kSize + x];
      if (v) c.drawPixel(lx + x, ly + y, v);
    }

  // "Mesh" + "Fox", tagline, status; version in the corner.
  const int tx = lx + logo::kSize + 12;
  c.setFont(&fonts::DejaVu24);
  c.setTextColor(t.text);
  c.drawString(strings::splash_name_1, tx, 34);
  c.setTextColor(kFoxOrange);
  c.drawString(strings::splash_name_2, tx + (int)c.textWidth(strings::splash_name_1), 34);
  c.drawFastHLine(tx, 62, (int)c.textWidth(strings::splash_name_1) + (int)c.textWidth(strings::splash_name_2), kFoxOrange);
  c.setFont(&fonts::DejaVu9);
  c.setTextColor(t.text_dim);
  c.drawString(strings::splash_tagline, tx, 68);
  if (status && status[0]) {
    c.setFont(&fonts::DejaVu12);
    c.setTextColor(t.text);
    c.drawString(status, tx, 88);
  }
  c.setFont(&fonts::DejaVu9);
  c.setTextColor(t.text_dim);
  c.setTextDatum(textdatum_t::top_right);
  c.drawString(strings::splash_version, 236, 122);
  c.setTextDatum(textdatum_t::top_left);
  c.setFont(&fonts::Font0);
}


}  // namespace ui
}  // namespace cm
