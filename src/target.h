#pragma once
// Hardware glue for MeshCore. MeshCore's helpers and the companion engine include <target.h> and expect
// `board`, `radio_driver`, `rtc_clock`, `sensors`, radio_init() and radio_new_identity() to exist.
// Radio set-up follows zbruceli/meshcore_cardputer (MIT), which found the settings that work on the Cap LoRa-1262.

#include <RadioLib.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#include <helpers/radiolib/CustomSX1262Wrapper.h>
#include <helpers/ESP32Board.h>
#include <helpers/AutoDiscoverRTCClock.h>
#include <helpers/SensorManager.h>

enum class BoardKind : uint8_t { Unknown, Cardputer, CardputerAdv };

class CardputerBoard : public ESP32Board {
public:
  // Starts M5Unified + the keyboard, detects the board, and on the Adv looks for the Cap LoRa-1262.
  void begin();
  const char* getManufacturerName() const override;

  BoardKind kind() const { return _kind; }
  bool hasCap() const { return _has_cap; }   // Cap LoRa-1262 found (its I/O expander answered)
  const char* kindName() const;
  uint8_t battPercent();

private:
  BoardKind _kind = BoardKind::Unknown;
  bool _has_cap = false;
};

// GPS is not wired up yet (phase 5); this only exposes the "gps" custom var the engine/app expect.
class CardputerSensors : public SensorManager {
public:
  int getNumSettings() const override { return 0; }
  const char* getSettingName(int) const override { return NULL; }
  const char* getSettingValue(int) const override { return NULL; }
  bool setSettingValue(const char*, const char*) override { return false; }
};

extern CardputerBoard board;
extern CustomSX1262 radio;
extern CustomSX1262Wrapper radio_driver;
extern AutoDiscoverRTCClock rtc_clock;
extern CardputerSensors sensors;

bool radio_init();                         // only call when board.hasCap()
mesh::LocalIdentity radio_new_identity();  // uses radio noise when the radio is up, else the ESP32 RNG
extern bool radio_ok;
