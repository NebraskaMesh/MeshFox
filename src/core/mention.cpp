#include "core/mention.h"

#include <stdio.h>
#include <string.h>

namespace cm {
namespace mention {

namespace {
char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

bool startsWithCi(const char* s, const char* prefix, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (!s[i] || lower(s[i]) != lower(prefix[i])) return false;
  }
  return true;
}

// Letters, digits, '_' and '-' continue a bare @name; anything else (space,
// punctuation, end, multi-byte UTF-8) ends it.
bool nameChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}
}  // namespace

bool mentions(const char* text, const char* name) {
  if (!text || !name) return false;
  const size_t n = strlen(name);
  if (n == 0) return false;
  for (const char* p = strchr(text, '@'); p; p = strchr(p + 1, '@')) {
    if (p[1] == '[') {
      if (startsWithCi(p + 2, name, n) && p[2 + n] == ']') return true;
    } else if (startsWithCi(p + 1, name, n)) {
      // A bare mention must end where the name ends, unless the name itself
      // ends in a character that cannot continue (e.g. an emoji).
      const char after = p[1 + n];
      if (!nameChar(after) || !nameChar(name[n - 1])) return true;
    }
  }
  return false;
}

size_t format(const char* name, char* out, size_t cap) {
  int len = snprintf(out, cap, "@[%s] ", name ? name : "");
  if (len < 0 || (size_t)len >= cap) {
    if (cap) out[0] = 0;
    return 0;
  }
  return (size_t)len;
}

}  // namespace mention
}  // namespace cm
