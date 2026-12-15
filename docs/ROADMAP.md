# MeshFox roadmap

## Next
- **MeshFox companion**: a Tamagotchi-style fox (based on the owner's character art) living on
  its own screen, Flipper Zero style. Needs (food, play, sleep) and a mood that rises with mesh
  activity: messages, adverts heard, new contacts. Sprites drawn in Stable Diffusion, reduced to
  about 64x64 and matched to the themes.

## Later: MeshFox for Flipper Zero (plan, not started)
Replaces the earlier idea of supporting the original Cardputer (it has no connector for the Cap
LoRa-1262, so it would only ever be a remote screen).

The Flipper Zero has no LoRa radio, so MeshFox there would be an **app (.fap) that drives a
MeshCore companion radio** rather than running the mesh itself:

- **Radio**: a small MeshCore board (e.g. a Heltec or RAK module) running the stock MeshCore
  companion firmware, wired to the Flipper's GPIO UART (TX/RX/GND, plus 3.3 V or 5 V power).
  The Flipper's Bluetooth can't connect out to a radio, so UART is the practical link.
- **Reuse**: the companion protocol code (`src/proto`), the data model (`src/model`) and the pure
  helpers (`src/core`) are plain C++ with no Arduino and no heap, so they can be built into a
  Flipper app (C++ without exceptions/RTTI). `LoopbackInterface` is swapped for a UART frame
  transport (the companion serial framing: `<` / `>` + 16-bit length).
- **New UI**: 128x64 one-colour screen and a 5-way pad + Back, no keyboard. Needs its own
  screens built on the Flipper GUI (ViewDispatcher, Submenu, TextInput, Popup) and an on-screen
  keyboard for messages; canned replies would help.
- **Limits to plan for**: little free RAM (roughly 100 KB for an app), so smaller contact,
  channel and message tables; no emoji images (text only); store history on the SD card.
- **First milestone**: connect to the radio over UART, list channels and contacts, read and send
  channel messages.

## Ideas
- Canned quick replies for one-key answers.
- Cursor editing inside the message box.
- More time-zone regions beyond North America.
