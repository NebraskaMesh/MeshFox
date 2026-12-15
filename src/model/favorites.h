#pragma once
// Favorite contacts, kept on the Cardputer (NVS "cardmesh"/"favs"): pinned to
// the top of Contacts. Identified by the first 6 bytes of the public key.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace cm {
namespace model {

constexpr size_t kFavMax = 32;

struct Favorites {
  uint8_t keys[kFavMax][6] = {};
  uint8_t count = 0;

  bool has(const uint8_t p[6]) const {
    for (uint8_t i = 0; i < count; i++)
      if (memcmp(keys[i], p, 6) == 0) return true;
    return false;
  }
  // Adds or removes; false when adding to a full list.
  bool set(const uint8_t p[6], bool on) {
    for (uint8_t i = 0; i < count; i++) {
      if (memcmp(keys[i], p, 6) == 0) {
        if (!on) {
          memmove(keys[i], keys[i + 1], (size_t)(count - i - 1) * 6);
          count--;
        }
        return true;
      }
    }
    if (!on) return true;
    if (count >= kFavMax) return false;
    memcpy(keys[count++], p, 6);
    return true;
  }
  // Blob: "CMFV" count keys..., no checksum needed beyond the length check.
  size_t serialize(uint8_t* out, size_t cap) const {
    const size_t len = 5 + (size_t)count * 6;
    if (cap < len) return 0;
    memcpy(out, "CMFV", 4);
    out[4] = count;
    memcpy(out + 5, keys, (size_t)count * 6);
    return len;
  }
  bool deserialize(const uint8_t* b, size_t len) {
    if (len < 5 || memcmp(b, "CMFV", 4) != 0 || b[4] > kFavMax || len != 5 + (size_t)b[4] * 6) return false;
    count = b[4];
    memcpy(keys, b + 5, (size_t)count * 6);
    return true;
  }
};

}  // namespace model
}  // namespace cm
