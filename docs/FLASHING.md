# Flashing MeshFox (Cardputer-Adv + Cap LoRa-1262)

## Which file?

| File | Flash at | Use it when |
|---|---|---|
| `MeshFox-<version>-CardputerADV-full.bin` | `0x0` | First install, or coming from any other firmware. Contains the bootloader, partition table and app. |
| `MeshFox-<version>-CardputerADV-update.bin` | `0x10000` | Updating a Cardputer that already runs MeshFox. Keeps your node identity, contacts, settings and messages. |

Check a download against `SHA256SUMS.txt` if you like.

## Web flasher (Chrome or Edge on a computer)

1. Open **https://espressif.github.io/esptool-js/**
2. Put the Cardputer-Adv in download mode: hold **G0**, plug in USB (or press reset), let go.
   The screen stays dark; that's normal.
3. Set the baud rate to **115200**, click **Connect** and pick the USB serial port.
4. First install only: click **Erase Flash** and wait.
5. Enter the address (`0x0` for the full file, `0x10000` for the update file) and choose the file.
6. Click **Program** and wait for 100 %, then press reset.

**ESPHome Web** (https://web.esphome.io) also works with the **full** file only (it always writes
at 0x0).

## SD card launcher (M5Launcher and similar)

Copy the `-update.bin` file to the card and install it from the launcher. Launchers install the
app part only, so use the update file.

## esptool (command line)

```sh
esptool --chip esp32s3 --baud 115200 write-flash 0x0 MeshFox-<version>-CardputerADV-full.bin
```

## Notes

- Erasing flash creates a **new node identity** (new public key). Contacts on other devices need
  your new advert or QR code.
- "No serial data received": put the device back into download mode (G0) and retry at 115200.
- Reporting a bug: a photo of the screen helps. If the device restarted, the serial log (USB,
  115200 baud) from just before the restart helps most.
