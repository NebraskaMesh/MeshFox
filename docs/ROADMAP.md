# MeshFox roadmap

## Next
- **MeshFox companion**: a Tamagotchi-style fox (based on the owner's character art) living on
  its own screen, Flipper Zero style. Needs (food, play, sleep) and a mood that rises with mesh
  activity: messages, adverts heard, new contacts. Sprites drawn in Stable Diffusion, reduced to
  about 64x64 and matched to the themes.

## Later: MeshFox for Flipper Zero (plan, not started)
Replaces the earlier idea of supporting the original Cardputer (it has no connector for the Cap
LoRa-1262, so it would only ever be a remote screen).

The Flipper's built-in Sub-GHz radio (TI CC1101) cannot receive or send LoRa: it only does
FSK/OOK/ASK, and it does not give the app raw I/Q samples to decode LoRa chirps in software. So
the Flipper version needs a LoRa radio next to it. Two routes, to be decided by a first test:

1. **SX1262 add-on, MeshFox runs the mesh itself.** An add-on board on the GPIO header with a
   Semtech SX1262 (the same chip as the Cap LoRa-1262), for example the Electronic Cats
   "Flipper Add-On: SubGhz" (CC1101 + SX1262). Its open-source `flipper-sx1262-lora` app (MIT)
   shows the SX1262 driver working on the Flipper. A true standalone node, like the Cardputer.
   Risk: memory. A Flipper app gets roughly 100 KB of RAM; MeshCore needs Ed25519/AES and its
   contact and channel tables. **First test: does a trimmed MeshCore engine fit and run?**
2. **Connect to a MeshCore companion radio over Bluetooth.** A stock MeshCore companion device
   (Heltec, RAK, T-Deck, ...) does the radio work; the Flipper is screen and keys. Open question:
   the Flipper firmware's Bluetooth API is peripheral-only (it acts as a keyboard or serial device
   for a phone) and does not offer connecting out to another device, so this needs either
   central-mode support in the firmware or a different link. **First test: can a Flipper app
   connect to a companion's Bluetooth serial service?** Fallback: the companion's serial port
   wired to the Flipper's GPIO UART (`<` / `>` + 16-bit length framing), which certainly works.

Common to both:
- **Reuse**: `src/proto` (companion protocol), `src/model` (store) and `src/core` (helpers) are
  plain C++ with no Arduino and no heap; they build into a Flipper app (C++ without exceptions or
  RTTI). For route 2 the engine stays on the radio and only `LoopbackInterface` is replaced by a
  Bluetooth or UART frame transport.
- **New UI**: 128x64 one-colour screen, 5-way pad + Back, no keyboard. Flipper GUI views
  (ViewDispatcher, Submenu, TextInput, Popup), an on-screen keyboard for messages, canned replies.
- **Limits**: smaller contact, channel and message tables; text only (no emoji images); history
  on the SD card.
- **First milestone**: list channels and contacts, read and send channel messages.

## Ideas
- **"Heard" count on sent messages**: after sending a channel message, show how many times it was
  heard repeated by the mesh (like the MeshCore phone app's "Heard N repeats"), next to the
  message in the chat.
- Canned quick replies for one-key answers.
- Cursor editing inside the message box.
- More time-zone regions beyond North America.
