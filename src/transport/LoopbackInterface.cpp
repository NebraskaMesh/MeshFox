#include "LoopbackInterface.h"
#include <string.h>

void LoopbackInterface::enable() { _enabled = true; }
void LoopbackInterface::disable() { _enabled = false; }
bool LoopbackInterface::isEnabled() const { return _enabled; }
bool LoopbackInterface::isConnected() const { return _enabled; }
// Busy when the engine -> UI queue is full, so MeshCore waits instead of dropping a frame.
bool LoopbackInterface::isWriteBusy() const { return _rtu_count >= MAX_QUEUED_FRAMES; }

// Ring buffer push: the write index is (head + count) % size.
bool LoopbackInterface::push(FrameSlot slots[], uint8_t& head, uint8_t& count, const uint8_t* src, size_t len) {
  if (count >= MAX_QUEUED_FRAMES || len == 0 || len > MAX_FRAME_SIZE) return false;
  uint8_t tail = (uint8_t)((head + count) % MAX_QUEUED_FRAMES);
  memcpy(slots[tail].data, src, len);
  slots[tail].len = len;
  count++;
  return true;
}

size_t LoopbackInterface::pop(FrameSlot slots[], uint8_t& head, uint8_t& count, uint8_t* out) {
  if (count == 0) return 0;
  memcpy(out, slots[head].data, slots[head].len);
  size_t len = slots[head].len;
  head = (uint8_t)((head + 1) % MAX_QUEUED_FRAMES);
  count--;
  return len;
}

// Engine -> UI.
size_t LoopbackInterface::writeFrame(const uint8_t src[], size_t len) {
  return push(_radio_to_ui, _rtu_head, _rtu_count, src, len) ? len : 0;
}

// UI -> engine.
size_t LoopbackInterface::checkRecvFrame(uint8_t dest[]) {
  return pop(_ui_to_radio, _utr_head, _utr_count, dest);
}

bool LoopbackInterface::uiSend(const uint8_t* frame, size_t len) {
  return push(_ui_to_radio, _utr_head, _utr_count, frame, len);
}

size_t LoopbackInterface::uiReceive(uint8_t* out) {
  return pop(_radio_to_ui, _rtu_head, _rtu_count, out);
}

bool LoopbackInterface::uiHasFrame() const { return _rtu_count > 0; }
