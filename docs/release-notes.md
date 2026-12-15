**MeshFox** is a standalone MeshCore firmware for the M5Stack Cardputer-Adv with the Cap LoRa-1262:
chat over the mesh from the Cardputer's keyboard, no phone needed. This is the first public beta.

### Install
- New install: flash `MeshFox-…-full.bin` at `0x0` (web flasher: https://espressif.github.io/esptool-js/, 115200 baud).
- Update or SD card launcher: `MeshFox-…-update.bin` at `0x10000` (keeps your identity, contacts and settings).
- Step-by-step flashing: `docs/FLASHING.md` in this repository. How to use it: `docs/USER_GUIDE.md`.

### Highlights
- Channels (public, #hashtag, private) with QR sharing, direct messages, emoji and @mentions
- Contacts with favourites, filters, QR add/share, and list-size controls (overwrite oldest, auto-add by type and range)
- Repeater login, status and command line
- GPS, automatic time zone, and a radar of nearby nodes
- Themes, sounds, setup wizard; message history kept across restarts

Full list: `CHANGELOG.md`. Please report bugs in the Issues tab.
