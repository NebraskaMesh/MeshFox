#include "core/contact_link.h"

#include <stdio.h>
#include <string.h>

namespace cm {
namespace contact_link {

namespace {

constexpr const char* kPrefix = "meshcore://contact/add?";

int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// URL-decodes [s, e) into out (cap incl. NUL). False on bad %XX or overflow.
bool urlDecode(const char* s, const char* e, char* out, size_t cap) {
  size_t n = 0;
  while (s < e) {
    char c = *s++;
    if (c == '+') {
      c = ' ';
    } else if (c == '%') {
      if (e - s < 2) return false;
      int hi = hexVal(s[0]), lo = hexVal(s[1]);
      if (hi < 0 || lo < 0) return false;
      c = (char)(hi * 16 + lo);
      s += 2;
    }
    if (n + 1 >= cap) return false;
    out[n++] = c;
  }
  out[n] = 0;
  return true;
}

bool keyMatch(const char* k, const char* ke, const char* want) {
  size_t n = strlen(want);
  return (size_t)(ke - k) == n && memcmp(k, want, n) == 0;
}

}  // namespace

bool parse(const char* url, Link& out) {
  if (!url) return false;
  while (*url == ' ') url++;
  const size_t pl = strlen(kPrefix);
  if (strncmp(url, kPrefix, pl) != 0) return false;
  bool have_name = false, have_key = false;
  Link l = {};
  l.type = 1;
  const char* p = url + pl;
  while (*p) {
    const char* amp = strchr(p, '&');
    const char* end = amp ? amp : p + strlen(p);
    while (end > p && (end[-1] == ' ' || end[-1] == '\r' || end[-1] == '\n')) end--;
    const char* eq = (const char*)memchr(p, '=', (size_t)(end - p));
    if (eq) {
      const char* v = eq + 1;
      if (keyMatch(p, eq, "name")) {
        if (!urlDecode(v, end, l.name, sizeof(l.name)) || !l.name[0]) return false;
        have_name = true;
      } else if (keyMatch(p, eq, "public_key")) {
        if (end - v != 64) return false;
        for (int i = 0; i < 32; i++) {
          int hi = hexVal(v[i * 2]), lo = hexVal(v[i * 2 + 1]);
          if (hi < 0 || lo < 0) return false;
          l.pub[i] = (uint8_t)(hi * 16 + lo);
        }
        have_key = true;
      } else if (keyMatch(p, eq, "type")) {
        if (end - v != 1 || v[0] < '1' || v[0] > '4') return false;
        l.type = (uint8_t)(v[0] - '0');
      }
    }
    if (!amp) break;
    p = amp + 1;
  }
  if (!have_name || !have_key) return false;
  out = l;
  return true;
}

size_t format(const char* name, const uint8_t pub32[32], uint8_t type, char* out, size_t cap) {
  if (!name || !pub32 || !out || cap == 0) return 0;
  size_t n = 0;
  auto put = [&](char c) -> bool {
    if (n + 1 >= cap) return false;
    out[n++] = c;
    return true;
  };
  for (const char* s = kPrefix; *s; s++)
    if (!put(*s)) goto full;
  for (const char* s = "name="; *s; s++)
    if (!put(*s)) goto full;
  for (const unsigned char* s = (const unsigned char*)name; *s; s++) {
    const unsigned char c = *s;
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.' || c == '~') {
      if (!put((char)c)) goto full;
    } else if (c == ' ') {
      if (!put('+')) goto full;
    } else {
      static const char kHex[] = "0123456789ABCDEF";
      if (!put('%') || !put(kHex[c >> 4]) || !put(kHex[c & 15])) goto full;
    }
  }
  for (const char* s = "&public_key="; *s; s++)
    if (!put(*s)) goto full;
  for (int i = 0; i < 32; i++) {
    static const char kHex[] = "0123456789abcdef";
    if (!put(kHex[pub32[i] >> 4]) || !put(kHex[pub32[i] & 15])) goto full;
  }
  {
    char t[8];
    snprintf(t, sizeof(t), "&type=%u", (unsigned)(type >= 1 && type <= 4 ? type : 1));
    for (const char* s = t; *s; s++)
      if (!put(*s)) goto full;
  }
  out[n] = 0;
  return n;
full:
  out[0] = 0;
  return 0;
}

}  // namespace contact_link
}  // namespace cm
