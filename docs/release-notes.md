**MeshFox v0.10.0**: standalone MeshCore firmware for the M5Stack Cardputer-Adv with the Cap LoRa-1262.

### Install
- New install: flash `MeshFox-…-full.bin` at `0x0` (web flasher: https://espressif.github.io/esptool-js/, 115200 baud).
- Update from v0.9.0 or SD card launcher: `MeshFox-…-update.bin` at `0x10000` (keeps your identity, contacts, settings and history).
- Step-by-step flashing: `docs/FLASHING.md`. How to use it: `docs/USER_GUIDE.md`.

### New in v0.10.0
- **MeshFox companion**: a fox pet that grows as you use the mesh (press `0`). Pat it, feed it (food can be turned off), check its stats.
- **Battery saving**: screen dim/off timer, GPS power save mode, CPU at 80 MHz, Bluetooth off.
- **Clearer hints**: Esc and arrow keys shown as keys on every screen.
- MeshFox never sends adverts automatically.

Full list: `CHANGELOG.md`. Please report bugs in the Issues tab.
