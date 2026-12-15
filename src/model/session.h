#pragma once
// One remote session with a repeater: login state, the last status reply and
// a short log of remote commands and their replies. Pure C++, fixed size.
// The client writes it; the UI reads it.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "proto/frames.h"  // proto::RepeaterStatus

namespace cm {
namespace model {

constexpr size_t kCliLines = 12;
constexpr size_t kCliLineMax = 160;

struct Session {
  enum State : uint8_t { Idle, LoggingIn, LoggedIn, LoginFailed, LoginTimeout };

  bool active = false;
  uint8_t prefix[6] = {};
  uint8_t state = Idle;
  bool admin = false;
  uint32_t login_deadline_ms = 0;

  bool has_status = false;
  proto::RepeaterStatus status = {};
  uint32_t status_rx_ms = 0;  // local millis when the status arrived
  bool status_pending = false;
  bool status_timeout = false;
  uint32_t status_deadline_ms = 0;

  bool cli_pending = false;
  uint32_t cli_deadline_ms = 0;

  bool matches(const uint8_t p[6]) const { return active && memcmp(prefix, p, 6) == 0; }

  // Starts (or keeps) the session for this repeater. A different repeater
  // clears everything from the previous one.
  void begin(const uint8_t p[6]) {
    if (matches(p)) return;
    *this = Session();
    active = true;
    memcpy(prefix, p, 6);
  }

  void addCli(const char* line) {
    size_t slot = (cli_head_ + cli_count_) % kCliLines;
    if (cli_count_ == kCliLines) {
      slot = cli_head_;
      cli_head_ = (cli_head_ + 1) % kCliLines;
    } else {
      cli_count_++;
    }
    size_t n = strlen(line);
    if (n > kCliLineMax) n = kCliLineMax;
    memcpy(cli_[slot], line, n);
    cli_[slot][n] = 0;
  }
  size_t cliCount() const { return cli_count_; }
  // i = 0 is the oldest line.
  const char* cliLine(size_t i) const { return cli_[(cli_head_ + i) % kCliLines]; }

 private:
  char cli_[kCliLines][kCliLineMax + 1] = {};
  size_t cli_head_ = 0;
  size_t cli_count_ = 0;
};

}  // namespace model
}  // namespace cm
