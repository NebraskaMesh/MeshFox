**MeshFox v0.11.0**: standalone MeshCore firmware for the M5Stack Cardputer-Adv with the Cap LoRa-1262.

### Install
- New install: flash `MeshFox-…-full.bin` at `0x0` (web flasher: https://espressif.github.io/esptool-js/, 115200 baud).
- Update from an earlier MeshFox or SD card launcher: `MeshFox-…-update.bin` at `0x10000` (keeps your identity, contacts, settings and history).
- Step-by-step flashing: `docs/FLASHING.md`. How to use it: `docs/USER_GUIDE.md`.

### New in v0.11.0
- **Charging indicator**: a lightning bolt and a filling battery while plugged in. Setup also shows the live battery voltage.
- **Join with a secret key**: type a channel name and its key, or join straight from a received message that contains a link or key.
- **Clearer errors** when adding a channel (already have it, no free slot, bad link or key).
- **Fixes**: GPS clock sync no longer says "radio did not accept"; older 64-digit share links work; screens change quickly again (full CPU speed while the screen is on).
- Settings from earlier versions are moved over automatically on the first start.

Full list: `CHANGELOG.md`. Please report bugs in the Issues tab.
