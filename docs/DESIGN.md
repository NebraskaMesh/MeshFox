# MeshFox design

MeshFox is a MeshCore firmware for the M5Stack Cardputer-Adv with the Cap
LoRa-1262. This is the developer overview; the user-facing guide is [USER_GUIDE.md](USER_GUIDE.md).

## Goals (priority order)
1. Channel management: public, #hashtag, private (random key); share as QR or link; leave.
2. Ease of use: the same keys everywhere, a hint bar on every screen, `?` help per screen, a
   setup wizard.
3. Contacts and repeater management, GPS, radar, settings.
4. A companion pet (planned).

Out of scope: ham mode (no callsign / power rules), the original Cardputer (no Cap connector).
Planned: a Flipper Zero app driving a companion radio over UART (see [ROADMAP.md](ROADMAP.md)).

## Hardware
- Cardputer-Adv: ESP32-S3 (8 MB flash), 240x135 ST7789, TCA8418 keyboard, 14-pin bus.
- Cap LoRa-1262: SX1262 with TCXO (DIO2 drives the RF switch, DIO3 TCXO at 1.8 V) and a GNSS
  receiver on UART (115200 8N1). Pins and quirks are in `platformio.ini` and `src/target.cpp`.
- `board.hasCap()` tells whether the Cap is fitted; without it MeshFox shows a notice.

## Architecture
The UI never calls the mesh directly. It speaks the MeshCore **companion protocol** (the frames
the phone apps use) to MeshCore's own companion engine running on the same chip:

```
ui::App (pure logic) -> model::Store <- proto::CompanionClient
       |                                   |  frames
 ui::render (M5Canvas)              LoopbackInterface (two in-memory queues)
                                           |
                            MyMesh + DataStore (MeshCore companion-v1.19.0, unmodified)
                                           |
                                      SX1262 radio
```

- `MyMesh` and `DataStore` are compiled from `.pio/libdeps/meshfox/MeshCore/examples/companion_radio`.
  The command, reply and push codes are mirrored in `src/proto/codes.h` with line references.
- `CompanionClient` runs the connect sequence (device query, app start, contacts, channels, sync),
  then one queued command at a time (`lastOp()` reports results). Sends are never retried.
- The engine announces nodes it adds with `PUSH_CODE_ADVERT` (key only) and nodes it heard but did
  not add with `PUSH_CODE_NEW_ADVERT`; the client fetches the full record for the first kind and
  lists the second kind as "Heard, not added".
- `model::Store` holds contacts (100), channels (40), a 128-message ring with unread counts, the
  heard list (16) and the repeater session. The message ring is saved to SPIFFS (`/mf_hist`) 2 s
  after a change and loaded at boot.
- `ui::App` is pure logic (lists, chat, overlays: Menu, Input, Confirm, Share, ColorEdit, Emoji,
  Wizard); `render.cpp` draws it into one 240x135 sprite per frame.
- Everything except `render.cpp`, `main.cpp` and `target.cpp` is plain C++17 with no Arduino
  includes and is unit-tested on the PC (`pio test -e native`).

## Folders
- `src/core/` pure helpers: channel keys and links, contact links, SHA-256, UTF-8, mentions,
  time zones, geo math, battery filter
- `src/proto/` companion protocol: frame builders/parsers, `CompanionClient`
- `src/model/` store, channels, favourites (migration only), saved passwords, repeater session
- `src/input/` keymap shared by every screen, key tracker (one event per key press)
- `src/gps/` NMEA parser
- `src/ui/` app logic, renderer, themes, strings (every user-facing text), emoji and logo data
- `src/transport/` LoopbackInterface
- `test/` native unit tests, one folder per area
- `tools/` emoji and logo generators, `make_release.py`

## Saved data
- NVS namespace `meshfox`: display, sound, units, time, repeater passwords, setup done, Transmit
  switch, power settings, the fox, old favourites (moved to the radio, then deleted). Builds before
  v0.11 used the namespace `cardmesh`; `migrateNvs()` copies it over once at boot, then erases it.
- SPIFFS: MeshCore's own files (identity, contacts, channels, prefs) and `/mf_hist`.

## Keys
| Key | Lists and menus | While typing |
|---|---|---|
| `;` `.` | up / down | type the character |
| `,` `/` | previous / next tab | type the character |
| Fn + `;` `.` | page up / down | scroll |
| `1`-`5` | jump to a tab | type |
| Tab | next tab | complete `@name` |
| Enter | open / select | send |
| `` ` `` | back | leave (draft kept) |
| `n` / `o` / `?` | new / options / help | - |
| Opt | - | emoji and mention picker |

## Safety
- Nothing is sent while Transmit is OFF (Setup; two presses to turn on; saved across restarts).
- Radio changes and anything destructive ask for confirmation in a sentence.

## Releases
`tools/make_release.py` merges bootloader + partitions + firmware into `-full.bin` (flash at 0x0)
and copies `firmware.bin` as `-update.bin` (flash at 0x10000), plus `SHA256SUMS.txt`. The version
comes from `splash_version` in `src/ui/strings.h` (keep `MESHFOX_VERSION` / `FIRMWARE_VERSION` in
`platformio.ini` in step). The GitHub workflow builds and tests every push and attaches the files
to a release when a `v*` tag is pushed.
