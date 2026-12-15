#include <Arduino.h>
#include <M5Cardputer.h>
#include <utility/PI4IOE5V6408_Class.hpp>
#include "target.h"

CardputerBoard board;

// The radio shares SCK/MOSI/MISO with the microSD slot. Default SPIClass at SPISettings() (1 MHz), as the
// sosprz and zbruceli firmwares do on the Cap LoRa-1262.
static SPIClass spi;
CustomSX1262 radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, spi, SPISettings());
CustomSX1262Wrapper radio_driver(radio, board);

ESP32RTCClock fallback_clock;
AutoDiscoverRTCClock rtc_clock(fallback_clock);
CardputerSensors sensors;

bool radio_ok = false;

void CardputerBoard::begin() {
  ESP32Board::begin();   // Arduino Wire on the Grove port (PIN_BOARD_SDA/SCL), battery ADC

  pinMode(PIN_SD_CS, OUTPUT);   // keep the SD card deselected so it ignores radio traffic
  digitalWrite(PIN_SD_CS, HIGH);

  auto cfg = M5.config();
  cfg.internal_imu = false;
  cfg.internal_mic = false;
  M5Cardputer.begin(cfg, true);   // display + the right keyboard reader for this board

  switch (M5.getBoard()) {
    case m5::board_t::board_M5Cardputer:    _kind = BoardKind::Cardputer; break;
    case m5::board_t::board_M5CardputerADV: _kind = BoardKind::CardputerAdv; break;
    default:                                _kind = BoardKind::Unknown; break;
  }

  // Cap LoRa-1262: its PI4IOE5V6408 I/O expander (0x43) sits on the Adv's internal I2C bus. If it answers, the
  // Cap is fitted. P0 powers the RF antenna switch and must be high before the radio can work.
  _has_cap = false;
  if (_kind == BoardKind::CardputerAdv) {
    m5::PI4IOE5V6408_Class io;
    if (io.begin()) {
      io.setDirection(0, true);
      io.setHighImpedance(0, false);
      io.digitalWrite(0, true);
      _has_cap = true;
    }
  }
}

const char* CardputerBoard::getManufacturerName() const {
  return _kind == BoardKind::Cardputer ? "M5Stack Cardputer (MeshFox)" : "M5Stack Cardputer-Adv (MeshFox)";
}

const char* CardputerBoard::kindName() const {
  switch (_kind) {
    case BoardKind::Cardputer:    return "Cardputer";
    case BoardKind::CardputerAdv: return "Cardputer-Adv";
    default:                      return "Unknown board";
  }
}

uint8_t CardputerBoard::battPercent() {
  int mv = getBattMilliVolts();
  int pct = (mv - 3300) * 100 / (4150 - 3300);
  return (uint8_t)constrain(pct, 0, 100);
}

bool radio_init() {
  fallback_clock.begin();
  rtc_clock.begin(Wire);
  if (!radio.std_init(&spi)) return false;

  // Keep the TCXO running in standby (STDBY_XOSC) instead of RadioLib's STDBY_RC, which stops it before every
  // TX and gives it only 5 ms to restart (found on the Cap LoRa-1262 by d4rkmen/plai, via zbruceli).
  radio.standbyXOSC = true;
  uint8_t fallback = RADIOLIB_SX126X_RX_TX_FALLBACK_MODE_STDBY_XOSC;
  radio.getMod()->SPIwriteStream(RADIOLIB_SX126X_CMD_SET_RX_TX_FALLBACK_MODE, &fallback, 1);
  radio.standby();
  radio_ok = true;
  return true;
}

// Without a working radio its noise can't be read: use the ESP32's hardware RNG instead.
class HardwareRNG : public mesh::RNG {
public:
  void random(uint8_t* dest, size_t sz) override { esp_fill_random(dest, sz); }
};

mesh::LocalIdentity radio_new_identity() {
  if (!radio_ok) {
    HardwareRNG rng;
    return mesh::LocalIdentity(&rng);
  }
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}
