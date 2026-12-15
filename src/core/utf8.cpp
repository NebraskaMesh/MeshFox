// UTF-8 + emoji cluster helpers, see utf8.h.
#include "core/utf8.h"

namespace cm {
namespace utf8 {

namespace {

const uint32_t ZWJ = 0x200D;

bool isRegionalIndicator(uint32_t cp) {
  return cp >= 0x1F1E6 && cp <= 0x1F1FF;
}

// Consume tail code points (variation selectors, keycap, skin tones, tags)
// while they follow. Stops at the first non-tail or at the NUL.
void skipTails(const char*& p) {
  for (;;) {
    const char* q = p;
    uint32_t cp = next(q);
    if (cp == 0 || !isClusterTail(cp)) return;
    p = q;
  }
}

}  // namespace

uint32_t next(const char*& p) {
  const uint8_t* s = reinterpret_cast<const uint8_t*>(p);
  uint8_t b = s[0];
  if (b == 0) return 0;
  if (b < 0x80) {  // ASCII
    p++;
    return b;
  }
  size_t n;
  uint32_t cp;
  uint8_t lo = 0x80, hi = 0xBF;
  if (b >= 0xC2 && b <= 0xDF) {
    n = 2;
    cp = b & 0x1Fu;
  } else if (b >= 0xE0 && b <= 0xEF) {
    n = 3;
    cp = b & 0x0Fu;
    if (b == 0xE0) lo = 0xA0;        // no overlong 3-byte forms
    else if (b == 0xED) hi = 0x9F;   // no surrogates
  } else if (b >= 0xF0 && b <= 0xF4) {
    n = 4;
    cp = b & 0x07u;
    if (b == 0xF0) lo = 0x90;        // no overlong 4-byte forms
    else if (b == 0xF4) hi = 0x8F;   // no code points above 10FFFF
  } else {
    // 0x80..0xC1 and 0xF5..0xFF are never valid lead bytes.
    p++;
    return 0xFFFD;
  }
  for (size_t i = 1; i < n; i++) {
    uint8_t c = s[i];
    uint8_t l = (i == 1) ? lo : 0x80;
    uint8_t h = (i == 1) ? hi : 0xBF;
    if (c < l || c > h) {  // bad or truncated continuation (NUL included)
      p++;
      return 0xFFFD;
    }
    cp = (cp << 6) | (c & 0x3Fu);
  }
  p += n;
  return cp;
}

size_t encode(uint32_t cp, char* out) {
  if (cp <= 0x7F) {
    out[0] = (char)cp;
    return 1;
  }
  if (cp <= 0x7FF) {
    out[0] = (char)(0xC0u | (cp >> 6));
    out[1] = (char)(0x80u | (cp & 0x3F));
    return 2;
  }
  if (cp <= 0xFFFF && !(cp >= 0xD800 && cp <= 0xDFFF)) {
    out[0] = (char)(0xE0u | (cp >> 12));
    out[1] = (char)(0x80u | ((cp >> 6) & 0x3F));
    out[2] = (char)(0x80u | (cp & 0x3F));
    return 3;
  }
  if (cp <= 0x10FFFF) {
    out[0] = (char)(0xF0u | (cp >> 18));
    out[1] = (char)(0x80u | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80u | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80u | (cp & 0x3F));
    return 4;
  }
  // Surrogate or out of range: U+FFFD.
  out[0] = (char)0xEF;
  out[1] = (char)0xBF;
  out[2] = (char)0xBD;
  return 3;
}

bool isEmojiBase(uint32_t cp) {
  if (cp >= 0x1F000 && cp <= 0x1FAFF) return true;
  if (cp >= 0x2600 && cp <= 0x27BF) return true;   // misc symbols + dingbats
  if (cp >= 0x2300 && cp <= 0x23FF) return true;   // misc technical
  if (cp >= 0x2B00 && cp <= 0x2BFF) return true;   // arrows / stars
  if (cp >= 0x2190 && cp <= 0x21FF) return true;   // arrows
  if (cp == 0x3030 || cp == 0x303D) return true;
  if (cp == 0x3297 || cp == 0x3299) return true;
  if (cp == 0x00A9 || cp == 0x00AE) return true;   // copyright, registered
  if (cp == 0x203C || cp == 0x2049) return true;   // !! and !?
  if (cp == 0x2122 || cp == 0x2139) return true;   // trademark, info
  if (cp == 0x24C2) return true;                   // circled M
  if (cp >= 0x25AA && cp <= 0x25FE) return true;   // squares
  if (cp == 0x2934 || cp == 0x2935) return true;   // arrows
  return false;
}

bool isClusterTail(uint32_t cp) {
  if (cp == 0xFE0F || cp == 0xFE0E) return true;   // emoji / text VS
  if (cp == 0x20E3) return true;                   // combining keycap
  if (cp >= 0x1F3FB && cp <= 0x1F3FF) return true; // skin tone modifiers
  if (cp >= 0xE0020 && cp <= 0xE007F) return true; // tag characters
  return false;
}

void skipClusterTail(const char*& p, uint32_t base) {
  skipTails(p);
  // Flag pair: a regional indicator base plus one following regional
  // indicator counts as one cluster.
  if (isRegionalIndicator(base)) {
    const char* q = p;
    uint32_t cp = next(q);
    if (isRegionalIndicator(cp)) p = q;
  }
  // ZWJ sequences: ZWJ + code point + that code point's tails, repeated.
  for (;;) {
    const char* q = p;
    uint32_t cp = next(q);
    if (cp != ZWJ) return;
    cp = next(q);
    if (cp == 0) return;  // dangling ZWJ at the end: consume nothing
    p = q;  // consume the ZWJ plus the joined code point (q is past both)
    skipTails(p);
  }
}

size_t prevBoundary(const char* s, size_t len) {
  if (len == 0) return 0;
  const char* p = s;
  size_t off = 0;
  size_t last = 0;
  while (off < len) {
    const char* q = p;
    uint32_t cp = next(p);
    if (cp == 0 || p == q) break;
    last = off;  // start of the last cluster seen
    skipClusterTail(p, cp);
    off = (size_t)(p - s);
  }
  return last;
}

size_t fitBytes(const char* s, size_t max_bytes) {
  const char* p = s;
  size_t off = 0;
  size_t last = 0;
  while (off < max_bytes) {
    const char* q = p;
    uint32_t cp = next(p);
    if (cp == 0 || p == q) break;
    skipClusterTail(p, cp);
    off = (size_t)(p - s);
    if (off <= max_bytes) last = off;
  }
  return last;
}

size_t countChars(const char* s) {
  const char* p = s;
  size_t n = 0;
  for (;;) {
    const char* q = p;
    uint32_t cp = next(p);
    if (cp == 0 || p == q) break;
    skipClusterTail(p, cp);
    n++;
  }
  return n;
}

}  // namespace utf8
}  // namespace cm