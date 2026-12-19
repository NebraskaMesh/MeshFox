#pragma once
// Every user-facing string lives here, so help text and labels stay in one place.
// Placeholders only: never a real callsign, name or location.

namespace strings {

// Status bar and hint bar
constexpr const char* app_title = "MeshFox";
constexpr const char* splash_name_1 = "Mesh";
constexpr const char* splash_name_2 = "Fox";
constexpr const char* splash_tagline = "MeshCore for Cardputer";
constexpr const char* splash_version = "v0.11.1-beta1";
constexpr const char* splash_starting = "Starting radio...";
constexpr const char* splash_ready = "Ready";
constexpr const char* splash_no_radio = "No LoRa Cap found";
constexpr const char* hint_phase0 = "Phase 0 test - receive only";

// Boot screen labels
constexpr const char* label_board = "Board:";
constexpr const char* label_cap = "Cap:";
constexpr const char* cap_found = "found";
constexpr const char* cap_not_found = "not found";
constexpr const char* label_radio = "Radio:";
constexpr const char* radio_ok = "OK";
constexpr const char* radio_fail = "FAIL";
constexpr const char* radio_not_used = "not used";
constexpr const char* label_node = "Node:";
constexpr const char* label_rf = "Freq/BW/SF/CR:";
constexpr const char* label_packets = "Packets heard:";
constexpr const char* label_last_key = "Last key:";

// Shown when a value is not available (no Cap, no mesh, no key yet)
constexpr const char* none = "-";

// --- Phase 1: tabs -----------------------------------------------------------
constexpr const char* tab_chats = "Chats";
constexpr const char* tab_contacts = "Contacts";
constexpr const char* tab_repeaters = "Repeaters";
constexpr const char* tab_gps = "GPS";
constexpr const char* tab_setup = "Setup";
constexpr const char* coming_soon = "Coming soon";

// Short labels for the 5-tab row (48 px per tab at 6 px per char), numbered
// so the 1-5 tab keys are visible on the row itself.
constexpr const char* tab_chats_short = "1Chat";
constexpr const char* tab_contacts_short = "2Cont";
constexpr const char* tab_repeaters_short = "3Rptr";
constexpr const char* tab_gps_short = "4GPS";
constexpr const char* tab_setup_short = "5Set";

// Larger-text tab cells (DejaVu9, centered in 48 px cells).
constexpr const char* tab_chats_cell = "1 Chats";
constexpr const char* tab_contacts_cell = "2 Conts";
constexpr const char* tab_repeaters_cell = "3 Rptrs";
constexpr const char* tab_gps_cell = "4 GPS";
constexpr const char* tab_setup_cell = "5 Setup";

// No LoRa Cap found: minimal screen, everything else comes later.
constexpr const char* no_cap_found = "No LoRa Cap found";
constexpr const char* no_cap_later_1 = "Remote mode (Bluetooth) comes";
constexpr const char* no_cap_later_2 = "in a later update";

// --- Phase 1: chat view ------------------------------------------------------
constexpr const char* label_draft = "Draft:";
constexpr const char* chat_empty = "No messages yet. Type to write one.";
constexpr const char* you = "You";  // sender shown for our own channel messages

// --- Phase 1: setup tab and transmit safety ----------------------------------
constexpr const char* label_name = "Name:";
constexpr const char* label_freq = "Freq:";
constexpr const char* label_radio_set = "BW/SF/CR:";
constexpr const char* label_tx_power = "TX:";
constexpr const char* transmit_off = "Transmit: OFF";
constexpr const char* transmit_on = "Transmit: ON";
constexpr const char* confirm_transmit = "Press Enter again to allow sending";
constexpr const char* send_off_status = "Sending is off - turn it on in Setup";
constexpr const char* send_failed = "Send failed";

// --- Phase 1: status messages --------------------------------------------------
constexpr const char* not_available = "Not available yet";

// --- Phase 1: hint bar (one line, 240 px wide) ---------------------------------
constexpr const char* hint_list = "1-5 Tabs  N New  O Options  ? Help";
constexpr const char* hint_soon = "LtRt Tabs  ? Help";
constexpr const char* hint_setup = "UpDn Move  Enter Change  ? Help";
constexpr const char* hint_chat_list = "Enter Send  Opt Emoji  Esc Leave";
constexpr const char* hint_mention_fmt = "Tab @%s  Enter Send";
constexpr const char* hint_chat_view = "Type to write  Enter Send  Esc Leave";

// --- Phase 1: help overlay (screen-specific, one line each) --------------------
constexpr const char* help_chats = "Left/Right: change tab (or Tab)\nn: new channel    o: channel options\nUp/Down: move\nFn + Up/Down: page up / down\nEnter: open the chat\nEsc: back    ?: close help";
constexpr const char* help_soon = "This tab is not built yet.\nLeft/Right: tabs    ?: close help";
constexpr const char* help_setup = "Up/Down: pick a setting\nEnter: change it\nTransmit: Enter twice to allow sending\nRadio changes ask first\nLeft/Right: change tab";
constexpr const char* help_chat_typing = "Letters type a message.\nEnter: send    Del: erase\nOpt: emoji and @mentions\nEsc: leave chat (draft kept)\nSending needs Transmit ON in Setup";
constexpr const char* help_chat_view = "Any letter starts a message.\nFn + Up/Down: scroll\nEsc: leave the chat\nSending needs Transmit ON in Setup";

// --- Phase 2b: channel management ------------------------------------------------
constexpr const char* menu_new_channel = "New channel";
constexpr const char* menu_join_hashtag = "Join #hashtag channel";
constexpr const char* menu_create_private = "Create private channel";
constexpr const char* menu_join_link = "Join from a share link";
constexpr const char* menu_join_key = "Join with a secret key";
constexpr const char* menu_join_message = "Join from a received message";
constexpr const char* prompt_key_name = "Channel name:";
constexpr const char* prompt_key = "Secret key (32 hex digits, spaces OK):";
constexpr const char* prompt_key_name_from_fmt = "Name the channel (key from %s):";
constexpr const char* status_add_bad_key = "Key must be 32 hex digits (0-9, a-f)";
constexpr const char* status_no_key_found = "No channel link or key in received messages";
constexpr const char* menu_share_channel = "Share channel";
constexpr const char* menu_leave_channel = "Leave channel";
constexpr const char* menu_cancel = "Cancel";

constexpr const char* prompt_hashtag = "Hashtag name (no #):";
constexpr const char* prompt_private = "Name for the new channel:";
constexpr const char* prompt_link = "Paste or type the meshcore:// link:";

constexpr const char* status_adding = "Adding...";
constexpr const char* status_add_failed = "Could not add: bad name, duplicate or no free slot";
constexpr const char* status_add_bad_name = "Could not add: bad channel name";
constexpr const char* status_add_bad_link = "Not a channel link (meshcore://channel/add?...)";
constexpr const char* status_add_duplicate = "You already have this channel";
constexpr const char* status_add_full = "No free channel slot - leave one first";
constexpr const char* status_add_busy = "Radio busy - try again";
constexpr const char* status_leaving = "Leaving...";
constexpr const char* status_busy = "Busy, try again in a moment";
constexpr const char* status_op_done = "Done";
constexpr const char* status_op_failed = "Failed - radio did not accept it";
constexpr const char* options_channels_only = "Options are for channels";
constexpr const char* confirm_leave_fmt = "Leave %s? Enter = yes, Esc = no";

// Overlay hint bar (one line) and help overlay (may span lines).
constexpr const char* hint_menu = "UpDn Move  Enter Pick  Esc Close";
constexpr const char* hint_input = "Enter OK  Esc Cancel";
constexpr const char* hint_confirm = "Enter Yes  Esc No";
constexpr const char* hint_share = "Scan with the MeshCore app  Esc Back";
constexpr const char* help_menu = "Up/Down: move    Enter: pick\nEsc: close the menu";
constexpr const char* help_input = "Type the name or link.\nEnter : OK    Esc : cancel";
constexpr const char* help_confirm = "Enter : yes    Esc : no";
constexpr const char* help_share = "Open this link in the MeshCore app.\nEsc : back";

// Share screen text next to the QR code.
constexpr const char* share_scan_1 = "Scan with the";
constexpr const char* share_scan_2 = "MeshCore app";

// --- Phase 5b: editable Setup ---------------------------------------------------
constexpr const char* label_radio_row = "Radio:";
constexpr const char* label_path_hash = "Path hash:";
constexpr const char* row_send_advert = "Send advert";
constexpr const char* unknown = "unknown";
constexpr const char* prompt_name = "New node name (max 31):";
constexpr const char* prompt_radio_custom = "MHz kHz SF CR, e.g. 910.525 62.5 7 5";
constexpr const char* prompt_tx_power = "TX power in dBm (1-22):";
constexpr const char* confirm_name_fmt = "Rename this node to %s?";
constexpr const char* confirm_radio = "Change radio? You will only hear nodes on the same settings.";
constexpr const char* menu_radio_preset = "Radio preset";
constexpr const char* preset_us = "USA/Canada (Recommended)";
constexpr const char* preset_custom = "Custom...";
constexpr const char* menu_path_hash = "Path hash size";
constexpr const char* hash_1 = "1-byte";
constexpr const char* hash_2 = "2-byte";
constexpr const char* hash_3 = "3-byte";
constexpr const char* menu_advert = "Send advert";
constexpr const char* advert_zero = "Nearby only (zero hop)";
constexpr const char* advert_flood = "Whole mesh (flood)";
constexpr const char* status_bad_radio = "Use MHz kHz SF CR, e.g. 910.525 62.5 7 5";
constexpr const char* status_bad_power = "Use 1 to 22";
constexpr const char* status_bad_name = "Enter a name";
constexpr const char* status_working = "Working...";
constexpr const char* status_advert_sent = "Advert queued";
// --- Display settings --------------------------------------------------------
constexpr const char* label_theme = "Theme:";
// --- Sound row -----------------------------------------------------------------
constexpr const char* label_sound = "Sound:";
constexpr const char* sound_off = "Off";
constexpr const char* sound_low = "Low";
constexpr const char* sound_high = "High";
// --- Time rows -----------------------------------------------------------------
constexpr const char* label_clock = "Clock:";
constexpr const char* clock_gps = "GPS (auto)";
constexpr const char* clock_manual = "Manual";
constexpr const char* row_set_time = "Set date & time";
constexpr const char* label_zone = "Time zone:";
constexpr const char* zone_auto_fmt = "Auto - %s";
constexpr const char* label_dst = "Daylight saving:";
constexpr const char* dst_auto = "Auto";
constexpr const char* dst_on = "On";
constexpr const char* dst_off = "Off";
constexpr const char* label_format = "Time format:";
constexpr const char* fmt_12 = "12-hour";
constexpr const char* fmt_24 = "24-hour";
constexpr const char* prompt_zone = "Hours from UTC (-6, 5.5) or A=Auto";
constexpr const char* prompt_datetime = "Local YYYY-MM-DD HH:MM";
constexpr const char* status_bad_zone = "Use e.g. -6, +5.5, 5:45 or A";
constexpr const char* status_bad_datetime = "Use YYYY-MM-DD HH:MM";
constexpr const char* status_gps_clock = "Clock follows GPS";
// --- Repeater session (client log lines) --------------------------------------
constexpr const char* cli_send_failed = "! not sent";
constexpr const char* cli_no_reply = "! no reply (logged in as admin?)";
// --- Repeater page ---------------------------------------------------------------
constexpr const char* rpt_login = "Log in";
constexpr const char* rpt_get_status = "Get status";
constexpr const char* rpt_send_command = "Command line";
constexpr const char* rpt_state_idle = "Not logged in";
constexpr const char* rpt_state_logging = "Logging in...";
constexpr const char* rpt_state_admin = "Logged in as admin";
constexpr const char* rpt_state_guest = "Logged in as guest";
constexpr const char* rpt_state_failed = "Login refused - check password";
constexpr const char* rpt_state_timeout = "No reply - out of range?";
constexpr const char* rpt_login_hint = "Blank password = guest";
constexpr const char* rpt_login_saved = "Saved password ready";
constexpr const char* rpt_status_hint = "Battery, uptime, noise, traffic";
constexpr const char* rpt_status_wait = "Waiting for reply...";
constexpr const char* rpt_status_none = "No reply - try again";
constexpr const char* rpt_status_got = "Shown below";
constexpr const char* rpt_cmd_hint_admin = "Type any command, see replies";
constexpr const char* rpt_cmd_hint_guest = "Needs admin login";
constexpr const char* rpt_cmd_wait = "Waiting for reply...";
constexpr const char* rpt_need_admin = "Log in as admin first";
constexpr const char* rpt_busy = "Radio busy - try again";
constexpr const char* rpt_log_header = "Command log";
// Quick commands (admin): label, hint, command sent.
constexpr const char* rpt_quick_label[] = {"Sync repeater clock", "Repeater: send advert", "Show neighbors", "Firmware version"};
constexpr const char* rpt_quick_hint[] = {"Sets it to this device's time", "Flood advert from the repeater", "Repeaters it hears directly", "ver"};
constexpr const char* rpt_quick_cmd[] = {"clock sync", "advert", "neighbors", "ver"};
constexpr size_t rpt_quick_count = 4;
constexpr const char* prompt_login = "Password (blank = guest)";
constexpr const char* prompt_command = "Command for the repeater";
constexpr const char* console_empty = "Type a command and press Enter.\nTry: ver, clock, neighbors,\nget radio, set name ..., help";
constexpr const char* console_wait = "...";
constexpr const char* hint_console = "Enter Send  Fn+UpDn Scroll  Esc Back";
constexpr const char* help_console = "Repeater command line.\nType a command, Enter sends it.\nReplies appear below it.\nFn + Up/Down: scroll the log\nEsc: back to the repeater page";
constexpr const char* hint_rpt_page = "UpDn Move  Enter Use  Esc Back";
constexpr const char* help_rpt_page = "Log in: blank password = guest.\nAdmin can send commands (ver,\nclock, neighbors, set ...).\nGet status: battery, traffic.\nEsc: back to list   ?: close";
// --- Repeaters tab -------------------------------------------------------------
constexpr const char* rpt_none = "No repeaters heard yet";
constexpr const char* rpt_direct = "Direct (0 hops)";
constexpr const char* rpt_hops_fmt = "%u hops away";
constexpr const char* rpt_one_hop = "1 hop away";
constexpr const char* rpt_no_path = "Route unknown (flood)";
constexpr const char* rpt_later = "Repeater login comes next";
constexpr const char* hint_repeaters = "UpDn Move  Enter Open  ? Help";
constexpr const char* help_repeaters = "Repeaters your radio has heard,\nnewest first, with hop count.\nEnter: log in, status, commands.\nLeft/Right: tabs    ?: close help";
// --- Contacts tab ----------------------------------------------------------------
constexpr const char* contacts_none = "No contacts yet";
constexpr const char* contacts_none_filter = "None of this type";
constexpr const char* contact_filter_names[] = {"All contacts", "Companions", "Repeaters", "Rooms", "Sensors"};
constexpr const char* showing_fmt = "Showing: %s";
constexpr const char* cp_send = "Send message";
constexpr const char* cp_open_rpt = "Open repeater page";
constexpr const char* cp_fav_on = "Favorite: Yes";
constexpr const char* cp_fav_off = "Favorite: No";
constexpr const char* cp_fav_hint = "Pinned to the top, never overwritten";
constexpr const char* cp_share_qr = "Share as QR code";
constexpr const char* cp_share_qr_hint = "Scan with the MeshCore app";
constexpr const char* cp_share_near = "Share nearby";
constexpr const char* cp_share_near_hint = "Re-sends its advert (zero hop)";
constexpr const char* cp_reset = "Reset path";
constexpr const char* cp_reset_hint = "Find a new route next message";
constexpr const char* cp_remove = "Remove contact";
constexpr const char* cp_remove_hint = "It comes back if it adverts again";
constexpr const char* cp_key = "Key";
constexpr const char* cp_loc = "Location";
constexpr const char* cp_route_unknown = "route unknown";
constexpr const char* cp_direct = "direct";
constexpr const char* cp_hops_fmt = "%u hops";
constexpr const char* cp_one_hop = "1 hop";
constexpr const char* confirm_remove_fmt = "Remove %s?";
constexpr const char* menu_new_contact = "Contacts";
constexpr const char* menu_add_link = "Add from link";
constexpr const char* menu_my_qr = "My contact (QR)";
constexpr const char* prompt_contact_link = "Paste meshcore://contact/add?...";
constexpr const char* status_bad_contact_link = "Not a contact link";
constexpr const char* my_contact_title = "My contact";
constexpr const char* label_manual_add = "Add contacts:";  // Setup row: Automatic / Manual
constexpr const char* label_aa_chat = "  Auto-add companions:";
constexpr const char* label_aa_rpt = "  Auto-add repeaters:";
constexpr const char* label_aa_room = "  Auto-add rooms:";
constexpr const char* label_aa_sensor = "  Auto-add sensors:";
constexpr const char* label_aa_hops = "Auto-add range:";
constexpr const char* aa_hops_any = "Any";
constexpr const char* aa_hops_direct = "Direct only";
constexpr const char* aa_hops_fmt = "Up to %u hops";
constexpr const char* aa_hops_one = "Up to %u hop";
constexpr const char* label_when_full = "When full:";
constexpr const char* when_full_overwrite = "Overwrite oldest";
constexpr const char* when_full_stop = "Stop adding";
constexpr const char* on_text = "On";
constexpr const char* off_text = "Off";
constexpr const char* cl_full_fmt = "Contact list full (%u/%u)";
constexpr const char* cl_full_hint_stop = "New nodes aren't added. Setup: When full";
constexpr const char* cl_full_hint_over = "Oldest non-favorites get replaced";
constexpr const char* cl_heard_fmt = "Heard, not added (%u)";
constexpr const char* cl_heard_hint = "Enter: see them and add";
constexpr const char* cl_count_fmt = "%u of %u contacts";
constexpr const char* cl_count_hint = "Favorites are never overwritten";
constexpr const char* heard_none = "Nothing heard yet";
constexpr const char* heard_add_hint = "Enter: add to contacts";
constexpr const char* hint_heard = "UpDn Move  Enter Add  Esc Back";
constexpr const char* manual_add_auto = "Automatic";
constexpr const char* manual_add_manual = "Manual";
constexpr const char* hint_contacts = "Enter Open  f Filter  n Add";
constexpr const char* hint_contact_page = "UpDn Move  Enter Use  Esc Back";
constexpr const char* help_contacts = "Favorites (star) first, then\nmost recently heard.\nEnter: contact page  f: filter\nn: add from link / my QR code\nList size and auto-add: Setup";
constexpr const char* help_contact_page = "Message, favorite, share by QR\nor nearby, reset its route, or\nremove it.  Esc: back to the list";
// --- First-run setup wizard -----------------------------------------------------
constexpr const char* wiz_header = "MeshFox setup";
constexpr const char* wiz_welcome_title = "Welcome to MeshFox";
constexpr const char* wiz_welcome_body = "Let's get your radio ready.\nIt takes about a minute.\n\nEnter: next     Esc: back";
constexpr const char* wiz_name_title = "Your node name";
constexpr const char* wiz_name_body = "Others see this name in chats\nand on the map. Type it, then\npress Enter.";
constexpr const char* wiz_radio_title = "Radio settings";
constexpr const char* wiz_radio_body = "Choose the radio preset your\nlocal mesh uses.";
constexpr const char* wiz_radio_us = "USA/Canada (Recommended)";
constexpr const char* wiz_radio_keep = "Keep current settings";
constexpr const char* wiz_time_title = "Time";
constexpr const char* wiz_time_body = "The clock and time zone come\nfrom GPS automatically.\nPick how times should look.";
constexpr const char* wiz_time_12 = "12-hour  (1:05p)";
constexpr const char* wiz_time_24 = "24-hour  (13:05)";
constexpr const char* wiz_tx_title = "Transmit";
constexpr const char* wiz_tx_body = "MeshFox starts with Transmit OFF\nso nothing is sent by accident.\nTurn it on to send messages.";
constexpr const char* wiz_tx_on = "Turn Transmit ON";
constexpr const char* wiz_tx_off = "Leave it OFF for now";
constexpr const char* wiz_keys_title = "Getting around";
constexpr const char* wiz_keys_body = "The arrow keys move around.\n1-5 jump to a tab.\nEnter opens, Esc goes back.\n?  shows help on any screen.";
constexpr const char* wiz_chats_title = "Chatting";
constexpr const char* wiz_chats_body = "Open a chat and just type;\nEnter sends.  Opt adds emoji\nand @mentions.  N on Chats\nadds or joins a channel.";
constexpr const char* wiz_more_title = "Around the tabs";
constexpr const char* wiz_more_body = "Repeaters: log in, status,\ncommands.  GPS: position,\nclock and Radar.  Setup: radio,\nthemes, sound, time.";
constexpr const char* wiz_done_title = "You're all set!";
constexpr const char* wiz_done_body = "Change anything later in the\nSetup tab (5), where you can\nalso run this setup again.\n\nPress Enter to start.";
constexpr const char* hint_wizard = "Enter Next  UpDn Choose  Esc Back";
constexpr const char* hint_wizard_name = "Type a name  Enter Next  Esc Back";
constexpr const char* row_rerun_setup = "Run setup again";
constexpr const char* status_need_name = "Type a name first";
// --- Emoji picker and mentions -------------------------------------------------
constexpr const char* emoji_recent = "Recent";
constexpr const char* status_text_full = "Text is full";
constexpr const char* fox_title = "MeshFox";
constexpr const char* hint_fox = "Enter Pat  f Feed  i Stats  Esc Back";
constexpr const char* hint_fox_nofood = "Enter Pat  i Stats  Esc Back";
constexpr const char* hint_fox_idle = "Any key to wake";
constexpr const char* help_fox = "Your MeshFox grows when you use\nthe mesh: messages, contacts,\nadverts, repeater logins.\nEnter: pat  f: feed  i: stats\nFood on/off: Setup";
constexpr const char* fox_full = "Not hungry right now";
constexpr const char* fox_food_off = "Food is off (Setup)";
constexpr const char* fox_patted = "Purr...";
constexpr const char* fox_fed = "Yum!";
constexpr const char* label_fox_food = "Fox food:";
// Battery saving (Setup rows and the GPS tab).
constexpr const char* label_gps_power = "GPS power:";
constexpr const char* gps_mode_always = "Always on";
constexpr const char* gps_mode_save = "Power save";
constexpr const char* gps_mode_off = "Off";
constexpr const char* label_screen_off = "Screen off:";
constexpr const char* label_battery = "Battery:";
constexpr const char* batt_state_on = "batt";
constexpr const char* batt_state_chg = "chg";
constexpr const char* batt_state_usb = "USB";
constexpr const char* screen_off_fmt = "%u min";
constexpr const char* screen_off_never = "Never";
constexpr const char* gps_off_setup = "GPS off (Setup)";
constexpr const char* gps_sleeping = "GPS sleeping - saving power";
constexpr const char* fox_lvl_fmt = "Level %d";
constexpr const char* fox_xp_fmt = "XP %lu/%lu";
constexpr const char* fox_xp_max_fmt = "XP %lu (max)";
constexpr const char* fox_fun = "Fun";
constexpr const char* fox_food = "Food";
constexpr const char* fox_new_msgs_fmt = "%lu new message%s";
constexpr const char* status_restarted_crash = "Restarted after a crash. Please report it";
constexpr const char* status_restarted_power = "Restarted: battery too low";
constexpr const char* hint_emoji = "Arrows Pick  Tab Group  Enter Add";
constexpr const char* help_emoji = "Emoji: Opt (or Fn+E) opens this\nin any text box. Space adds and\nkeeps it open, Enter adds+closes.\nTab/Shift+Tab: next/prev group.\n@ group: mention someone here";
// --- Radar ---------------------------------------------------------------------
constexpr const char* gps_radar = "Radar";
constexpr const char* gps_radar_hint = "Nodes around you by advert position";
constexpr const char* radar_title = "Radar";
constexpr const char* radar_no_origin = "No position yet:\nwait for a GPS fix or set\nyour advert location";
constexpr const char* radar_no_nodes = "No nodes with a location\n(for this filter)";
constexpr const char* radar_filter_names[] = {"All", "Repeaters", "Companions", "Rooms"};
constexpr const char* radar_auto = "auto";
constexpr const char* radar_src_gps = "GPS";
constexpr const char* radar_src_advert = "advert pos";
constexpr const char* hint_radar = "UpDn Pick  LtRt Zoom  f Filter  Esc Back";
constexpr const char* help_radar = "North is up. You are the center.\nUp/Down: pick a node (nearest first)\nLeft/Right: zoom in / out   a: auto\nf: filter   Enter: open the node\nEsc: back";
constexpr const char* type_repeater = "Repeater";
constexpr const char* type_companion = "Companion";
constexpr const char* type_room = "Room";
constexpr const char* type_sensor = "Sensor";
constexpr const char* label_units = "Units:";
constexpr const char* units_imperial = "Miles / feet";
constexpr const char* units_metric = "Kilometers / meters";
// --- GPS tab ------------------------------------------------------------------
constexpr const char* gps_no_data = "GPS: no data yet";
constexpr const char* gps_fix_fmt = "GPS: fix, %u sats";
constexpr const char* gps_search_fmt = "GPS: searching, %u sats";
constexpr const char* gps_lat = "Lat:";
constexpr const char* gps_lon = "Lon:";
constexpr const char* gps_alt_fmt = "Alt: %ld m  HDOP %u.%u";
constexpr const char* gps_utc = "UTC:";
constexpr const char* gps_set_clock = "Set clock from GPS";
constexpr const char* gps_use_position = "Advertise this position";
constexpr const char* gps_need_time = "No GPS time yet - wait for a fix";
constexpr const char* gps_need_fix = "No GPS fix yet - go outside";
constexpr const char* hint_gps = "UpDn Move  Enter Use  ? Help";
constexpr const char* help_gps = "Shows the Cap's GPS.\nRadar: nodes around you\nSet clock: fixes message times\nAdvertise position: your adverts\ncarry this location";
constexpr const char* label_text_size = "Text:";
constexpr const char* text_large = "Large";
constexpr const char* text_compact = "Compact";
constexpr const char* row_edit_colors = "Edit custom colors";
constexpr const char* theme_custom_name = "Custom";
constexpr const char* hint_color_edit = "UpDn Color role  LtRt Change  Esc Done";
constexpr const char* help_color_edit = "Up/Down: pick what to color\nLeft/Right: step through 16 colors\nThe Custom theme is used\nwhile you edit\nEsc: done (saved)";

}  // namespace strings
