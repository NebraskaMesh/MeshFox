#include "input/key_tracker.h"

namespace cm {
namespace input {

bool KeyTracker::wasHeld(uint8_t id) const {
  for (size_t i = 0; i < held_n_; i++)
    if (held_[i] == id) return true;
  return false;
}

bool KeyTracker::bounced(uint8_t id, uint32_t now_ms) const {
  for (size_t i = 0; i < kMaxKeys; i++)
    if (released_[i].used && released_[i].id == id && now_ms - released_[i].at_ms < kBounceMs) return true;
  return false;
}

void KeyTracker::noteReleased(uint8_t id, uint32_t now_ms) {
  size_t slot = 0;
  for (size_t i = 0; i < kMaxKeys; i++) {
    if (released_[i].used && released_[i].id == id) {
      slot = i;
      break;
    }
    if (!released_[i].used || released_[i].at_ms < released_[slot].at_ms) slot = i;  // oldest or free
  }
  released_[slot] = Released{id, now_ms, true};
}

size_t KeyTracker::update(const uint8_t* ids, size_t n, uint32_t now_ms, uint8_t* out, size_t out_max) {
  if (n > kMaxKeys) n = kMaxKeys;
  // Keys let go of since last time.
  for (size_t i = 0; i < held_n_; i++) {
    bool still = false;
    for (size_t k = 0; k < n; k++) still = still || ids[k] == held_[i];
    if (!still) noteReleased(held_[i], now_ms);
  }
  // Keys that went down.
  size_t count = 0;
  for (size_t k = 0; k < n; k++) {
    if (wasHeld(ids[k])) continue;
    bool dup = false;  // the same id twice in one list counts once
    for (size_t j = 0; j < k; j++) dup = dup || ids[j] == ids[k];
    if (dup || bounced(ids[k], now_ms)) continue;
    if (count < out_max) out[count++] = ids[k];
  }
  held_n_ = n;
  for (size_t k = 0; k < n; k++) held_[k] = ids[k];
  return count;
}

}  // namespace input
}  // namespace cm
