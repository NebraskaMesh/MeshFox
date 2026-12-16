# MeshFox

![MeshFox logo](docs/meshfox-logo.png)

MeshFox is a standalone [MeshCore](https://github.com/meshcore-dev/MeshCore) firmware for the
**M5Stack Cardputer-Adv** with the **Cap LoRa-1262**. The MeshCore engine runs on the Cardputer
itself, so you can chat over the mesh without a phone. The interface is built for the keyboard and
the small screen: the same keys work everywhere, every screen has a hint bar, and `?` shows help.

> Status: **beta** (v0.10.0). Daily use works; please report bugs in the Issues tab.

## Features

- **Chats**: public channel, `#hashtag` channels and private channels (random key); direct messages;
  delivery status; unread counts; message history kept across restarts.
- **Channel management**: create private channels, join #hashtag channels or a share link, share as a QR code or link, leave.
- **Contacts**: favourites on top, filter by type, contact page (message, share as QR, share nearby,
  reset route, remove), add from a `meshcore://` link, show your own contact as a QR code.
- **Contact list limits**: automatic or manual adding, auto-add by node type and hop range,
  "Heard, not added" list, and an *Overwrite oldest* option (favourites are never overwritten).
- **Repeaters**: log in (guest or admin, passwords remembered), status, and a command line with
  quick commands.
- **GPS** (Cap LoRa-1262): position, satellites, set the clock from GPS, advertise your position,
  automatic time zone (North America), and a **radar** that shows nearby nodes around you.
- **Messaging extras**: emoji (Twemoji) picker, `@mentions` with highlighting and Tab completion.
- **MeshFox companion**: a little fox pet (press `0`) that grows as you use the mesh.
- **Battery saving**: screen dim/off timer, GPS power save mode, lower CPU speed.
- **Setup**: node name, radio presets, TX power, path hash size (1/2/3 bytes), adverts, a
  Transmit switch, themes (built-in and custom colours), text size, sounds, units, time settings,
  and a first-run setup wizard with a short tutorial.

## Hardware

| | |
|---|---|
| Device | M5Stack Cardputer-Adv (ESP32-S3, 8 MB flash) |
| Radio | Cap LoRa-1262 (SX1262 + GNSS) |
| Original Cardputer | Not supported (it has no connector for the Cap) |

## Install

Download the files from the [Releases](../../releases) page, then follow
[docs/FLASHING.md](docs/FLASHING.md):

- `MeshFox-<version>-CardputerADV-full.bin`: first install, flash at `0x0` (web flasher or esptool).
- `MeshFox-<version>-CardputerADV-update.bin`: update an existing MeshFox, flash at `0x10000`,
  or install from an SD card launcher. Keeps your node identity, contacts and settings.

Then read the [user guide](docs/USER_GUIDE.md). Plans for the future: [docs/ROADMAP.md](docs/ROADMAP.md).

## Build from source

Requires [PlatformIO](https://platformio.org/).

```sh
pio run -e cardmesh            # build the firmware
pio test -e native             # unit tests on your PC (no hardware needed)
python tools/make_release.py   # full + update .bin files into release/
```

The build environment is still called `cardmesh` (the project's old name) so that saved settings
from earlier versions keep working.

## How it works

The UI talks to MeshCore's official companion engine (`MyMesh`, compiled unmodified from
`companion-v1.19.0`) through the same companion protocol the phone apps use, over an in-memory
link. See [docs/DESIGN.md](docs/DESIGN.md).

## Credits and licences

- MeshFox is released under the MIT licence (see [LICENSE](LICENSE)).
- [MeshCore](https://github.com/meshcore-dev/MeshCore): MIT.
- Cap LoRa-1262 radio settings: thanks to
  [zbruceli/meshcore_cardputer](https://github.com/zbruceli/meshcore_cardputer) and
  [Stachugit/MeshCore-Cardputer-ADV](https://github.com/Stachugit/MeshCore-Cardputer-ADV) (both MIT).
- Emoji graphics: [Twemoji](https://github.com/jdecked/twemoji) by Twitter, Inc. and other
  contributors, licensed [CC-BY 4.0](https://creativecommons.org/licenses/by/4.0/). Converted to
  13×13 bitmaps by `tools/gen_emoji.py`.
- Logo: original artwork, drawn in code by `tools/logo_art.py`.
