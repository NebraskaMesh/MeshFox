# MeshFox user guide

MeshFox runs MeshCore on the M5Stack Cardputer-Adv with the Cap LoRa-1262. This guide covers the
keys, each tab, and where every setting lives. On the device, `?` shows help for the current
screen, and the bar at the bottom always lists the keys that work right now.

## First start

The first time MeshFox starts, a short setup wizard asks for:

1. **Node name**: how others see you on the mesh.
2. **Radio preset**: pick your region's preset (for the USA/Canada: 910.525 MHz, BW 62.5 kHz,
   SF7, CR5). Everyone you want to talk to must use the same settings.
3. **Time**: 12 or 24 hour clock. The clock is set from GPS once the Cap has a fix.
4. **Transmit**: whether MeshFox may send. You can change this later in Setup.

It ends with three tutorial pages. You can run it again from **Setup → Run setup again**.

## Keys

The arrow keys are the four keys marked with arrows: `;` up, `.` down, `,` left, `/` right.
The hint bar draws them as ▲▼ and ◀▶, and Esc is the `` ` `` key in the top-left corner.

| Key | In lists and menus | While typing |
|---|---|---|
| `;` `.` | Move up / down | Type the character |
| `,` `/` | Previous / next tab | Type the character |
| Fn + `;` `.` | Page up / down | Scroll the chat |
| `1` to `5` | Jump to a tab | Type the digit |
| Tab | Next tab | Complete an `@name` |
| Enter | Open / select | Send |
| Esc (the `` ` `` key) | Back | Leave (the draft is kept) |
| `0` | Visit the MeshFox companion | Type the digit |
| `n` | New (channel, contact) | |
| `o` | Options for the highlighted chat | |
| `?` | Help for this screen | |
| Opt (or Fn + `e`) | | Emoji and @mention picker |

## 1 Chats

Channels and direct messages, newest first, with unread counts. Messages that mention you are
marked.

- **Enter** opens a chat. Start typing to write; **Enter** sends.
- **n** → *New channel*:
  - *Join #hashtag channel*: everyone who joins the same name is in the same channel.
  - *Create private channel*: a channel with a random key; share it with the people you want in it.
  - *Join from a share link*: paste or type a `meshcore://` channel link.
  - *Join with a secret key*: type the channel name, then its 32-digit key (spaces are fine).
  - *Join from a received message*: finds the newest received message with a channel link or a
    key and joins it (for a key it asks you to name the channel). No copying needed.
- **o** on a channel → *Share channel* (QR code or link) or *Leave channel*.
- **Mentions**: type `@` and the first letters of a name; the hint bar shows the match and **Tab**
  completes it as `@[Name]`. The picker (Opt) also lists people who wrote in this channel.
- **Sending needs Transmit ON** (Setup). Your messages show as pending, sent, delivered or failed.
- Message history (the last 128 messages) is saved and comes back after a restart.

## 2 Contacts

Favourites (⭐) first, then the most recently heard. The last row shows how full the list is
(for example *37 of 100 contacts*).

- **f** filters by type: All, Companions, Repeaters, Rooms, Sensors.
- **Enter** opens the contact page: *Send message* (or *Open repeater page*), *Favorite*,
  *Share as QR code*, *Share nearby* (re-sends its advert), *Reset path*, *Remove*, its key and
  its location with distance from you.
- **n** → *Add from link* (a `meshcore://contact/add?...` link) or *My contact (QR)* to let a
  phone scan you.
- **Heard, not added (N)** appears at the top when nodes were heard but not added (manual mode,
  a type or range limit, or a full list). Open it and press **Enter** on a node to add it.
- **Contact list full**: a banner at the top says so and what happens next. See *Contacts* in
  Setup.

## 3 Repeaters

Repeaters your radio has heard, newest first, with hop counts. **Enter** opens a repeater:

- **Log in**: a blank password logs in as guest. Passwords that work are remembered.
- **Get status**: battery, uptime, noise and traffic.
- **Quick commands** (admin): sync the repeater's clock, make it advert, show its neighbours,
  firmware version.
- **Command line** (admin): type any repeater command and see the reply, like the phone app.

## 4 GPS

Shows the Cap's GPS: fix, satellites, position, altitude and UTC time.

- **Set clock from GPS**: sets the device clock (message times depend on it).
- **Advertise this position**: your adverts carry this location.
- **Radar**: nodes around you, placed by the position in their adverts. North is up and you are
  in the centre. `;` `.` pick a node (nearest first), `,` `/` zoom, `a` auto zoom, `f` filter,
  **Enter** opens the node.

## 5 Setup

| Setting | What it does |
|---|---|
| Name | Your node name |
| Radio | Region preset, or custom frequency / bandwidth / SF / CR |
| TX | Transmit power (dBm) |
| Path hash | 1, 2 or 3 bytes (must match your mesh) |
| Send advert | Announce yourself (zero hop, or flood to the whole mesh) |
| Transmit | Allow sending. Press Enter twice to turn it on. Kept across restarts |
| Theme, Text, Edit custom colors | Look of the screen |
| Sound | Off, Low, High |
| Units | Metric or imperial (radar and distances) |
| Clock, Time zone, Daylight saving, Time format | Clock from GPS or set by hand, automatic or fixed zone, DST on/off/auto, 12/24 h |
| Add contacts | **Automatic**: every node heard is added. **Manual**: only the types you turn on below |
| Auto-add companions / repeaters / rooms / sensors | In Manual mode, which types are still added automatically |
| Auto-add range | Only add nodes within this many hops (Any, Direct only, up to N hops) |
| When full | **Stop adding**, or **Overwrite oldest**: replace the contact heard least recently. Favourites are never overwritten |
| Fox food | Whether the fox gets hungry (On/Off) |
| GPS power | **Power save** (default): the GPS wakes for up to 90 s, then sleeps about 15 min. **Always on**, or **Off** |
| Screen off | Turn the screen off after 1, 2, 5 or 10 minutes without a key press (default 10), or Never |
| Run setup again | The first-run wizard |

The contact list holds 100 contacts, kept in the radio's own flash (no SD card needed).

## MeshFox companion

Press `0` on a main tab to visit your fox. It is a small game, like the Flipper Zero's pet.

- It earns XP when you use the mesh: sending and receiving messages, new contacts, adverts and
  repeater logins. There are 10 levels.
- Its mood shows on its face: happy, content, bored, sad, hungry (if *Fox food* is on), sleepy at
  night, and excited for a few seconds when a message arrives.
- **Enter** pats it, **f** feeds it, **i** shows its stats, **Esc** goes back.
- After 5 minutes without a key press the fox appears with a clock and the unread count. Any key
  brings back the screen you were on.

## Battery saving

- The screen dims 30 seconds after your last key and turns off after the *Screen off* time. The
  first key on a dark screen only turns it back on. A new message lights it dimly for 10 seconds.
- With *GPS power: Power save*, the GPS tab says *GPS sleeping* while the GPS rests. Opening the
  GPS tab or radar wakes it within about a minute and keeps it awake while you look.
- MeshFox never sends adverts on its own. Use *Setup → Send advert* when you want to be seen.

## Status bar

Time, radio state, unread count, GPS and battery. The battery shows a one-minute average, so it
does not jump between two values.

When the Cardputer is plugged in, a lightning bolt replaces the percent and the battery fills up in a
loop. The Cardputer-Adv cannot report charging itself, so MeshFox notices it from the battery
voltage: a few seconds after plugging in, or up to about 10 minutes if it was already plugged in at
start. With the battery switch off on USB the bar shows "USB" (it is not charging then).
Setup's last line shows the battery live, for example `Battery: 4146mV +28 chg`: the voltage, the
biggest jump in the last 30 seconds, and whether MeshFox thinks it is on battery (`batt`),
charging (`chg`) or on USB with the battery switch off (`USB`).

If MeshFox restarted because of a crash, it says so when it starts. Please report that, ideally
with the serial log (USB, 115200 baud).

## Updating

Install the `-update.bin` file of a new release (see [FLASHING.md](FLASHING.md)). Your node
identity, contacts, channels, settings and message history are kept.
