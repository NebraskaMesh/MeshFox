#pragma once
// In-memory stand-in for the serial port. MeshCore's engine and the CardMesh UI exchange
// frames through two small ring queues instead of a wire, so the_mesh.startInterface(loopback)
// works without any hardware link. Fixed-size buffers only, no dynamic allocation.

#include <stddef.h>
#include <stdint.h>
#include <helpers/BaseSerialInterface.h>

class LoopbackInterface : public BaseSerialInterface {
public:
  static const size_t MAX_QUEUED_FRAMES = 8;   // frames per direction

  void enable() override;
  void disable() override;
  bool isEnabled() const override;

  bool isConnected() const override;   // connected while enabled
  bool isWriteBusy() const override;   // true while the engine -> UI queue is full
  size_t writeFrame(const uint8_t src[], size_t len) override;  // engine -> UI
  size_t checkRecvFrame(uint8_t dest[]) override;               // UI -> engine

  // UI side. uiSend queues a frame for the engine (false when that queue is full),
  // uiReceive pops the next frame for the UI (0 when empty), uiHasFrame() peeks.
  bool uiSend(const uint8_t* frame, size_t len);
  size_t uiReceive(uint8_t* out);
  bool uiHasFrame() const;

private:
  struct FrameSlot {
    size_t len;
    uint8_t data[MAX_FRAME_SIZE];
  };

  static bool push(FrameSlot slots[], uint8_t& head, uint8_t& count, const uint8_t* src, size_t len);
  static size_t pop(FrameSlot slots[], uint8_t& head, uint8_t& count, uint8_t* out);

  FrameSlot _ui_to_radio[MAX_QUEUED_FRAMES];
  FrameSlot _radio_to_ui[MAX_QUEUED_FRAMES];
  uint8_t _utr_head = 0;   // read index, UI -> engine
  uint8_t _utr_count = 0;
  uint8_t _rtu_head = 0;   // read index, engine -> UI
  uint8_t _rtu_count = 0;
  bool _enabled = false;
};
