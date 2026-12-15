# Changelog

## v0.9.0 (first public release)

First public beta of MeshFox for the M5Stack Cardputer-Adv with the Cap LoRa-1262.

**Messaging**
- Chats tab with channels and direct messages, unread counts, delivery status.
- Public, #hashtag and private channels; join from a share link; share as QR code or link; leave.
- Emoji picker (Twemoji) and `@mentions` (highlighted, mention sound, Tab completes a name).
- Message history (last 128 messages) and unread counts are kept across restarts.

**Contacts**
- Favourites first (kept on the radio, so the phone app sees them), filter by type.
- Contact page: message, favourite, share as QR, share nearby, reset path, remove, location.
- Add from a `meshcore://` link; show your own contact as a QR code.
- Automatic or manual adding, auto-add by type and hop range, "Heard, not added" list,
  "When full: Overwrite oldest" (never removes favourites), list-full banner and count.
- New contacts show up right away (no reboot needed).

**Repeaters**
- Log in (guest or admin, remembered passwords), status, quick commands and a command line.

**GPS**
- Fix, satellites, position, UTC; set the clock from GPS; advertise your position.
- Automatic time zone (North America), daylight saving on/off/auto, 12/24 h.
- Radar of nearby nodes with zoom, filter and node pages.

**Setup and look**
- First-run wizard with a short tutorial.
- Node name, radio presets, TX power, path hash 1/2/3 bytes, adverts, Transmit switch (saved).
- Themes, custom colours, text size, sounds, units.

**Fixes from beta testing**
- Characters no longer repeat when typing fast (each key press counts once; bounce filtered).
- Battery percentage no longer flickers (one-minute average).
- A notice at start-up when the previous run ended in a crash.
