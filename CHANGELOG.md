# Changelog

## Unreleased

- Everything now uses the MeshFox name: build environment `meshfox` (`pio run -e meshfox`),
  `MESHFOX_VERSION`, and the settings storage. Settings saved by older versions (stored under the
  old name) are moved over automatically at the first start, so nothing is lost when updating.

## v0.10.0

**MeshFox companion**
- A little fox that lives in the firmware, like the Flipper Zero's pet (no AI, just a game).
  Press `0` on a main tab to visit it.
- It grows (10 levels) when you use the mesh: messages, new contacts, adverts, repeater logins.
- Moods: happy, content, bored, sad, hungry, sleepy at night, excited when a message arrives.
- Enter pats it, `f` feeds it, `i` shows stats. Food can be turned off in Setup (*Fox food*).
- After 5 minutes without a key press the fox appears with a clock and unread count.

**Battery saving**
- Screen: full brightness for 30 s after a key, then dim, then off after the *Screen off* time
  (1, 2, 5, 10 min or Never). A new message lights the screen dimly for 10 s.
  The first key on a dark screen only turns it back on. Nothing is drawn while it is off.
- GPS: *GPS power* in Setup: *Power save* (default: on for up to 90 s, or until it has a fix and
  the time, then asleep for about 15 min), *Always on* or *Off*. The GPS tab and radar keep it awake.
  The GPS only sends the two sentences MeshFox reads.
- CPU at 80 MHz, Bluetooth off, the GPS tab refreshes every 2 s, no cursor redraws while dim.

**Easier to read**
- Hint bars show Esc and arrow keys (▲▼ ◀▶) as keys instead of `` ` `` `;` `.` `,` `/`;
  help pages say Up/Down, Left/Right and Esc.
- Opt, Esc and other key names are drawn as keys in every hint bar.

**Other**
- No adverts are ever sent automatically; only *Setup → Send advert* sends one.
- LICENSE is the plain MIT text; third-party credits moved to NOTICE.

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
