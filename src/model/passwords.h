#pragma once
// Repeater passwords that worked, so the Log in box can start filled in.
// Small fixed book (8 repeaters), newest first; saved as one NVS blob.
// Pure C++ for native tests.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace cm {
namespace model {

constexpr size_t kPwEntries = 8;
constexpr size_t kPwMax = 15;  // MeshCore login passwords are at most 15 chars

struct PasswordBook {
  struct Entry {
    uint8_t prefix[6];
    char pw[kPwMax + 1];
  };
  Entry e[kPwEntries] = {};
  uint8_t count = 0;

  // Saved password for this repeater, or nullptr.
  const char* find(const uint8_t p[6]) const {
    for (uint8_t i = 0; i < count; i++)
      if (memcmp(e[i].prefix, p, 6) == 0) return e[i].pw;
    return nullptr;
  }

  // Saves (or updates) a password; it becomes the newest entry. An empty
  // password removes the entry instead. Returns true when the book changed.
  bool remember(const uint8_t p[6], const char* pw) {
    if (!pw || !pw[0]) return forget(p);
    size_t n = strlen(pw);
    if (n > kPwMax) return false;
    const char* old = find(p);
    if (old && strcmp(old, pw) == 0 && memcmp(e[0].prefix, p, 6) == 0) return false;
    forget(p);
    if (count == kPwEntries) count--;  // drop the oldest
    memmove(&e[1], &e[0], sizeof(Entry) * count);
    memcpy(e[0].prefix, p, 6);
    memset(e[0].pw, 0, sizeof(e[0].pw));
    memcpy(e[0].pw, pw, n);
    count++;
    return true;
  }

  bool forget(const uint8_t p[6]) {
    for (uint8_t i = 0; i < count; i++) {
      if (memcmp(e[i].prefix, p, 6) == 0) {
        memmove(&e[i], &e[i + 1], sizeof(Entry) * (count - i - 1));
        count--;
        memset(&e[count], 0, sizeof(Entry));
        return true;
      }
    }
    return false;
  }

  // Blob: "CMPW" ver count, then count * (6 + 16) bytes, then a byte sum.
  size_t serialize(uint8_t* out, size_t cap) const {
    const size_t len = 6 + (size_t)count * sizeof(Entry) + 1;
    if (cap < len) return 0;
    memcpy(out, "CMPW", 4);
    out[4] = 1;
    out[5] = count;
    for (uint8_t i = 0; i < count; i++) {
      memcpy(out + 6 + i * 22, e[i].prefix, 6);
      memcpy(out + 6 + i * 22 + 6, e[i].pw, 16);
    }
    uint8_t sum = 0;
    for (size_t k = 0; k + 1 < len; k++) sum = (uint8_t)(sum + out[k]);
    out[len - 1] = sum;
    return len;
  }

  bool deserialize(const uint8_t* b, size_t len) {
    if (len < 7 || memcmp(b, "CMPW", 4) != 0 || b[4] != 1 || b[5] > kPwEntries) return false;
    if (len != 6 + (size_t)b[5] * 22 + 1) return false;
    uint8_t sum = 0;
    for (size_t k = 0; k + 1 < len; k++) sum = (uint8_t)(sum + b[k]);
    if (sum != b[len - 1]) return false;
    PasswordBook nb;
    nb.count = b[5];
    for (uint8_t i = 0; i < nb.count; i++) {
      memcpy(nb.e[i].prefix, b + 6 + i * 22, 6);
      memcpy(nb.e[i].pw, b + 6 + i * 22 + 6, 16);
      nb.e[i].pw[kPwMax] = 0;
    }
    *this = nb;
    return true;
  }
};

}  // namespace model
}  // namespace cm
