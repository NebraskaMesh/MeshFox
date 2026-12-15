#pragma once
// Turns the keyboard's "keys held right now" list into one event per new key
// press. The old code sent the newest held key whenever the NUMBER of held
// keys changed, so fast typing (press b while a is still down, then let go of
// a) typed b twice. This tracks each key by its position instead, and ignores
// a key that comes back within kBounceMs of being released (switch bounce).
// Pure C++17, tested natively.

#include <stddef.h>
#include <stdint.h>

namespace cm {
namespace input {

class KeyTracker {
 public:
  static constexpr size_t kMaxKeys = 12;      // keys held at once that we track
  static constexpr uint32_t kBounceMs = 30;   // re-press faster than this = bounce

  // ids: the keys held now (any stable id per physical key, e.g. row*16+col).
  // Writes the ids that went down since the last call into out (in the order
  // given) and returns how many.
  size_t update(const uint8_t* ids, size_t n, uint32_t now_ms, uint8_t* out, size_t out_max);

 private:
  struct Released {
    uint8_t id;
    uint32_t at_ms;
    bool used;
  };
  bool wasHeld(uint8_t id) const;
  bool bounced(uint8_t id, uint32_t now_ms) const;
  void noteReleased(uint8_t id, uint32_t now_ms);

  uint8_t held_[kMaxKeys] = {};
  size_t held_n_ = 0;
  Released released_[kMaxKeys] = {};
};

}  // namespace input
}  // namespace cm
