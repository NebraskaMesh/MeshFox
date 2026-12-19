#pragma once
// MeshFox UI logic: tabs, lists, chat view, draft, transmit safety.
// Pure C++17: no Arduino, no heap. The renderer (src/ui/render.cpp, later
// phase) reads the getters below and draws; App never touches the display.

#include <stddef.h>
#include <stdint.h>

#include "input/keymap.h"
#include "model/store.h"
#include "proto/frames.h"
#include "ui/theme.h"
#include "gps/nmea.h"
#include "core/tz.h"
#include "core/geo.h"
#include "core/utf8.h"
#include "core/mention.h"
#include "pet/pet.h"
#include "core/power.h"
#include "ui/emoji.h"

namespace cm {
namespace ui {

// Rows exposed to the renderer per list: every channel and contact can be a
// row, plus a few status rows.
constexpr size_t kMaxRows = model::kMaxChannels + model::kMaxContacts + 4;
constexpr size_t kNameMaxUi = 33;     // node names in the UI (32 + NUL)
constexpr size_t kDraftMax = 140;     // draft length cap in characters
constexpr size_t kInputMax = 200;     // overlay text field cap in characters
constexpr size_t kShareTextMax = 220; // share link buffer, including NUL
constexpr size_t kTitleMax = model::kNameMax + 1;
constexpr size_t kPreviewMax = 48;    // characters, plus NUL

// Row icon for the renderer: a primitive glyph in the row's icon box.
enum RowIcon : uint8_t { None = 0, Public, Hashtag, Private, Direct, Contact, Setting, Repeater, Room, Sensor };

// One list row for the renderer: title line, unread badge (0 = none) and a
// one-line preview of the newest message ("" when there is none). icon picks
// the glyph, last_ts is the unix time of the newest activity (0 = unknown).
struct Row {
  char title[kTitleMax];
  uint32_t unread;
  char preview[kPreviewMax];
  uint8_t icon = None;
  uint32_t last_ts = 0;
  bool mention = false;  // an unread message here mentions us
};

// Result of the pending channel change, as returned by ChannelActions::op_result.
enum class OpResult : uint8_t { None = 0, Pending = 1, Ok = 2, Failed = 3 };

// Screen modes. While anything but Normal is open, normal tab keys do nothing.
enum class Mode : uint8_t { Normal, Menu, Input, Confirm, Share, ColorEdit, Emoji, Wizard };

// Channel management operations, supplied by the wiring code so App stays pure
// and testable. A null member (or no setChannelActions call) means "not
// available": the features then show the not-available status.
struct ChannelActions {
  int (*add_private)(const char* name);  // < 0: bad name, duplicate or no free slot
  int (*join_hashtag)(const char* name);
  int (*join_link)(const char* text);
  bool (*leave)(uint8_t idx);
  size_t (*share)(uint8_t idx, char* out, size_t cap);
  uint8_t (*op_result)();  // OpResult of the change started since the last poll
  // Joins a channel from a name and its 16-byte secret key (< 0 as for add_private).
  int (*join_key)(const char* name, const uint8_t key[16]);
};

// Settings operations for the editable Setup tab, supplied by the wiring code.
// A null member (or no setSettingsActions call) means "not available". The
// set_* functions return false when the change could not be started; the
// result then arrives through op_result() like the channel changes.
struct SettingsActions {
  bool (*set_name)(const char* name);
  bool (*set_radio)(uint32_t freq_khz, uint32_t bw_hz, uint8_t sf, uint8_t cr);
  bool (*set_tx_power)(int8_t dbm);
  bool (*set_path_hash)(uint8_t mode);  // 0=1-byte, 1=2-byte, 2=3-byte
  bool (*send_advert)(bool flood);
  uint8_t (*op_result)();  // OpResult of the change started since the last poll
  const proto::DeviceInfo* (*device_info)();
};

// Sends one message. Returns true when the message left the radio.
using SendFn = bool (*)(const model::ConvId& conv, const char* text);

// Parses "MHz kHz SF CR" text (e.g. "910.525 62.5 7 5") with integer math:
// freq 150..2500 MHz, bw 7..500 kHz, sf 5..12, cr 5..8. Returns false on any
// bad token or out-of-range value.
bool parseRadioText(const char* text, uint32_t* freq_khz, uint32_t* bw_hz, uint8_t* sf,
                    uint8_t* cr);

// Time settings hooks for the Setup "Time" rows, supplied by the wiring code.
struct TimeHooks {
  void (*on_change)();             // settings changed: save them
  bool (*set_clock)(uint32_t utc); // set the device clock (manual date/time)
  uint32_t (*now_utc)();           // current device time, 0 when unknown
};

// Contact management actions for the Contacts tab. The radio's reply comes
// back through SettingsActions::op_result (one queued op at a time).
struct ContactActions {
  bool (*remove)(const uint8_t pub32[32]);
  bool (*reset_path)(const uint8_t pub32[32]);
  bool (*share)(const uint8_t pub32[32]);             // zero-hop re-send of its advert
  // Adds a contact from a meshcore://contact/add link: 0 queued, 1 not a
  // valid contact link, 2 radio busy.
  uint8_t (*add_link)(const char* url);
  // Builds the QR link for a contact (or for us when pub32 is null).
  bool (*link_for)(const uint8_t* pub32, char* out, size_t cap);
  bool (*set_manual_add)(bool manual);
  // Favourite flag on the radio (kept by the engine, never overwritten when
  // the list is full).
  bool (*set_favorite)(const uint8_t pub32[32], bool on);
  // Auto-add config (proto::AUTOADD_* bits, hop limit 0 = any). autoadd()
  // returns false when the radio does not support it.
  bool (*autoadd)(uint8_t* config, uint8_t* max_hops);
  bool (*set_autoadd)(uint8_t config, uint8_t max_hops);
  // Adds a heard node to the contact list.
  bool (*add)(const uint8_t pub32[32], uint8_t type, const char* name);
};

// Repeater actions for the Repeaters tab; results show up in store.session.
struct RepeaterActions {
  bool (*login)(const uint8_t pub32[32], const char* password);  // "" = guest
  bool (*status)(const uint8_t pub32[32]);
  bool (*command)(const uint8_t pub32[32], const char* command);
  // A password that worked before for this repeater, or nullptr (may be null).
  const char* (*saved_password)(const uint8_t pub32[32]);
};

// Sounds the App asks for; the wiring code plays them (takeSound()).
enum class Sound : uint8_t { None, Select, Send, Fail, Mention };

// GPS actions for the GPS tab, supplied by the wiring code. Results come back
// through SettingsActions::op_result like the other settings changes.
struct GpsActions {
  bool (*set_clock)(uint32_t unix_time);
  bool (*set_location)(int32_t lat_e6, int32_t lon_e6);
};

// "2026-12-14 05:30:12" from unix seconds (UTC). Pure helper for the GPS tab.
void formatUtc(uint32_t unix_time, char* out, size_t cap);

class App {
 public:
  App(model::Store& store, SendFn send);

  // One key press: mapped with input::mapKey (typing state is internal) and
  // applied. Sets dirty() when something visible changed.
  void handleKey(const input::KeyEvent& key);

  // --- Renderer getters -------------------------------------------------------
  // Tabs: 0 Chats, 1 Contacts, 2 Repeaters, 3 GPS, 4 Setup.
  int tab() const { return tab_; }
  const char* tabName() const;

  size_t rowCount() const { return row_count; }
  const Row& row(size_t i) const { return rows[i]; }  // i < rowCount()
  size_t highlight() const { return highlight_; }

  // Chat view. chatMsg(i) is in display order: i == 0 oldest, last newest,
  // newest at the bottom of the screen. chatScroll() is the index of the
  // BOTTOMMOST visible message; the renderer draws the window above it.
  bool inChat() const { return in_chat_; }
  const model::ConvId& chatConv() const { return chat_conv_; }
  const char* chatTitle() const { return chat_title; }
  size_t chatCount() const { return chat_count_; }
  const model::Message* chatMsg(size_t i) const { return chat_[i]; }
  size_t chatScroll() const { return chat_top_; }

  const char* draft() const;
  bool typing() const { return typing_; }

  // Setup tab data (read-only node info) and the transmit gate.
  void setSelfInfo(const proto::SelfInfo* info);
  const proto::SelfInfo* selfInfo() const { return self_info_; }
  bool transmitOn() const { return transmit_on_; }
  // Restores the saved Transmit switch at startup (the wiring code saves it).
  void setTransmitOn(bool on) { transmit_on_ = on; }
  // Shows a status message (e.g. "restarted after a crash").
  void showStatus(const char* s) { setStatus(s); }

  const char* status() const { return status_; }
  // Call every loop with millis(): status messages clear themselves after
  // kStatusMs, except while a channel change or the Transmit confirm waits.
  void tick(uint32_t now_ms);
  static constexpr uint32_t kStatusMs = 4000;
  bool helpVisible() const { return help_; }

  // Channel management: set once at startup (nullptr disables the features).
  void setChannelActions(const ChannelActions* actions) { actions_ = actions; }
  void setSettingsActions(const SettingsActions* actions) { settings_ = actions; }
  // Display settings (theme, text size, custom colors). on_change runs after
  // every change so the wiring can save them; it may be null.
  void setDisplay(DisplaySettings* ds, void (*on_change)()) { display_ = ds; display_changed_ = on_change; }
  // GPS tab data (the wiring keeps the Fix updated) and its actions.
  // Sound level (0 Off, 1 Low, 2 High), owned by the wiring code; Setup gets a
  // "Sound:" row when set. on_change is called after the level changes.
  void setSoundLevel(uint8_t* level, void (*on_change)()) { sound_level_ = level; sound_changed_ = on_change; }
  // The sound to play now, if any; clears it.
  Sound takeSound() { Sound s = pending_sound_; pending_sound_ = Sound::None; return s; }
  // Time rows (clock source, manual time, zone, DST, 12/24 h) in Setup.
  void setTime(tz::TimeSettings* ts, const TimeHooks* hooks) { time_ = ts; time_hooks_ = hooks; }
  void setRepeaterActions(const RepeaterActions* ra) { rpt_actions_ = ra; }
  // True while a repeater's page is open on the Repeaters tab.
  bool repeaterOpen() const { return rpt_open_; }

  // --- MeshFox companion ----------------------------------------------------------
  // `0` on a main tab list opens the fox screen; after kIdleMs without a key the
  // fox fills the screen (idle animation) until any key is pressed. on_change
  // runs after the fox or its food setting changed, so the wiring can save it.
  static constexpr uint32_t kIdleMs = 5u * 60u * 1000u;
  enum class FoxAction : uint8_t { None, Pat, Eat };
  void setPet(pet::Pet* p, void (*on_change)()) { pet_ = p; pet_changed_ = on_change; }
  const pet::Pet* petPtr() const { return pet_; }
  bool inFox() const { return in_fox_; }
  bool foxIdle() const { return fox_idle_; }
  bool foxStats() const { return fox_stats_; }
  // Pat / eat animation still playing (for 2 s after the key).
  FoxAction foxAction() const { return (fox_action_ != FoxAction::None && now_ms_ - fox_action_ms_ < 2000) ? fox_action_ : FoxAction::None; }
  pet::Mood foxMood() const;
  uint32_t petNow() const;            // device unix time, 0 if unknown
  // True while something on screen animates (the renderer redraws faster).
  bool animating() const { return in_fox_ || fox_idle_; }
  uint32_t lastKeyMs() const { return last_key_ms_; }

  // --- Contacts tab: favorites, filter, a page per contact ----------------------
  enum ContactFilter : uint8_t { CfAll, CfCompanions, CfRepeaters, CfRooms, CfSensors, CfCount };
  void setContactActions(const ContactActions* ca) { contact_actions_ = ca; }
  bool contactPageOpen() const { return cp_open_; }
  bool heardPageOpen() const { return hd_open_; }
  uint8_t contactFilter() const { return cp_filter_; }

  // --- First-run setup wizard (Mode::Wizard) --------------------------------------
  // Welcome, node name, radio preset, time, transmit, three tutorial pages,
  // done. Steps that need the radio are skipped without one. on_done runs when
  // the user finishes (the wiring code saves "setup done"). Setup has a row
  // to run it again.
  enum WizStep : uint8_t { WzWelcome, WzName, WzRadio, WzTime, WzTransmit, WzTutKeys, WzTutChats, WzTutMore, WzDone };
  static constexpr size_t kWizMaxSteps = 9;
  void setWizardDone(void (*on_done)()) { wz_on_done_ = on_done; }
  void startWizard();
  WizStep wizardStep() const { return (WizStep)wz_steps_[wz_index_]; }
  size_t wizardIndex() const { return wz_index_; }
  size_t wizardCount() const { return wz_count_; }
  size_t wizardOption() const { return wz_opt_; }
  size_t wizardOptionCount() const;
  const char* wizardOptionText(size_t i) const;
  const char* wizardName() const { return wz_name_; }

  // --- Mentions ----------------------------------------------------------------
  // Our node name ("" until the radio has told us).
  const char* selfName() const { return self_info_ ? self_info_->node_name : ""; }
  // True for an incoming message that @mentions us.
  bool mentionsMe(const model::Message& m) const;

  // --- Emoji picker (Mode::Emoji) ---------------------------------------------
  // Opened with Opt (or Fn+E) from a chat draft, a text box or the console.
  // Groups: "@" (people in this channel, for mentions), "Recent" (when any),
  // then the emoji groups. Emoji groups are a grid kEmojiCols wide.
  static constexpr size_t kEmojiCols = 13;
  static constexpr size_t kRecentMax = 26;
  static constexpr size_t kMentionMax = 12;
  size_t pickerGroupCount() const { return picker_group_count_; }
  size_t pickerGroup() const { return picker_group_; }
  const char* pickerGroupName(size_t g) const;
  bool pickerIsMentions(size_t g) const;
  size_t pickerItemCount(size_t g) const;
  uint32_t pickerEmoji(size_t g, size_t i) const;    // code point (emoji groups)
  const char* pickerName(size_t i) const { return mention_names_[i]; }  // "@" group
  size_t pickerPos() const { return picker_pos_; }
  // The text of the field the picker types into (shown under the grid).
  const char* pickerField() const {
    return picker_target_ == PtInput ? input_text_ : picker_target_ == PtConsole ? console_draft_ : draft_;
  }

  // --- Radar (GPS tab): nodes with an advert position, around our position ---
  struct RadarTarget {
    uint8_t contact;  // index into the store's contacts
    float dist_m;
    float bearing;    // degrees from north
  };
  enum RadarFilter : uint8_t { RfAll, RfRepeaters, RfCompanions, RfRooms, RfCount };
  // Our position for the radar: the GPS fix when valid, else our advert position.
  void setSelfPosition(const int32_t* latlon) { self_pos_ = latlon; }
  // Units: *metric != 0 shows km/m instead of mi/ft; Setup gets a row.
  void setUnits(uint8_t* metric, void (*on_change)()) { metric_ = metric; units_changed_ = on_change; }
  bool metric() const { return metric_ && *metric_; }
  bool inRadar() const { return in_radar_; }
  bool radarOrigin(int32_t& lat, int32_t& lon, bool& from_gps) const;
  size_t radarCount() const { return radar_count_; }
  const RadarTarget& radarTarget(size_t i) const { return radar_[i]; }
  size_t radarSelected() const { return radar_sel_; }
  float radarRange() const { return radar_range_; }
  bool radarAuto() const { return radar_auto_; }
  uint8_t radarFilter() const { return radar_filter_; }
  const model::Store& store() const { return store_; }
  uint32_t nowUtc() const { return (time_hooks_ && time_hooks_->now_utc) ? time_hooks_->now_utc() : 0; }
  // The repeater command line (console): log of commands/replies + prompt.
  static constexpr size_t kConsoleMax = 140;
  bool inConsole() const { return in_console_; }
  const char* consoleDraft() const { return console_draft_; }
  const char* repeaterName() const { return rpt_name_; }
  size_t consoleCount() const;
  const char* consoleLine(size_t i) const;  // 0 = oldest
  bool consolePending() const;
  size_t consoleScroll() const { return console_scroll_; }  // newest line shown
  void setGps(const gps::Fix* fix, const GpsActions* actions) { gps_fix_ = fix; gps_actions_ = actions; }
  // Battery saving: the Setup rows "GPS power:" and "Screen off:" edit *ps and
  // call on_change (the wiring saves it). gps_sleeping: power save has the
  // module asleep right now; the GPS tab says so.
  void setPower(power::Settings* ps, void (*on_change)()) { power_ = ps; power_changed_ = on_change; }
  void setGpsSleeping(bool s) { gps_sleeping_ = s; }
  // Live battery line in Setup: voltage, the biggest recent jump and the
  // charging guess (0 battery, 1 charging, 2 USB with the battery off).
  void setBattery(int mv, int step_mv, uint8_t charge) {
    batt_mv_ = mv;
    batt_step_ = step_mv;
    batt_charge_ = charge;
  }
  bool gpsSleeping() const { return gps_sleeping_; }
  const DisplaySettings* display() const { return display_; }
  // Custom color editor (Mode::ColorEdit): the role being edited.
  int editRole() const { return edit_role_; }
  Mode mode() const { return mode_; }
  // True while a channel change is pending (renderer/wiring can poll it).
  bool waiting() const { return waiting_; }

  // Menu overlay: title, item list and selection.
  const char* menuTitle() const { return menu_title_; }
  size_t menuCount() const { return menu_count_; }
  const char* menuItem(size_t i) const { return menu_items_[i]; }  // i < menuCount()
  size_t menuIndex() const { return menu_index_; }

  // Input overlay: prompt line and the typed text.
  const char* inputPrompt() const { return input_prompt_; }
  const char* inputText() const { return input_text_; }

  // Confirm and Share overlays.
  const char* confirmText() const { return confirm_text_; }
  const char* shareName() const { return share_name_; }
  const char* shareText() const { return share_text_; }

  // Screen-specific help line and hint-bar line, both from strings.h.
  const char* helpText() const;
  const char* hint() const;
  // While typing "@Al" in a channel chat: the name Tab would complete it to
  // ("Alice"), or nullptr. Recent senders in this chat come first, then contacts.
  const char* mentionSuggestion() const;

  bool dirty() const { return dirty_; }
  void clearDirty() { dirty_ = false; }
  // Rebuild the current list or chat from the Store (call when the Store
  // changed outside a key press, e.g. after sync or a new message).
  void refresh();

 private:
  void rebuild();                 // rebuild the current tab's row list
  void buildChats();              // channels + direct conversations, newest first
  void buildContacts();           // contacts sorted by name
  void buildRepeaters();          // Repeaters tab: repeaters heard, newest first
  void buildGps();                // GPS tab: fix, position, time + actions
  void gpsOpen(size_t row);
  void buildSetup();              // read-only info + Transmit row
  void openHighlighted();         // Open on the current list row
  void handleSetupOpen();         // two-step transmit toggle
  void openChat(const model::ConvId& conv);
  void refreshChat();             // reload the open conversation's messages
  void sendDraft();               // Send while typing
  void appendChar(char c);
  void eraseChar();
  void setStatus(const char* s);
  void handleNew();               // 'n': New channel menu (Chats tab only)
  void handleOptions();           // 'o': channel options menu (Chats tab only)
  void openChannelMenu(uint8_t idx);
  void handleOverlay(input::Action a, const input::KeyEvent& key);  // Menu/Input/Confirm/Share
  void pickMenuItem();
  void confirmInput();
  void confirmLeave();
  void closeOverlay();
  void pollOpResult();            // refresh(): check op_result() while waiting
  void appendInputChar(char c);
  void setupOpen(size_t row);      // Enter on a Setup row
  void confirmYes();               // Enter in the Confirm overlay
  void startSetting(bool ok);      // common tail of every settings change
  void displayChanged();
  void stepEditColor(int dir);     // , / in the color editor
  void eraseInputChar();

  enum MenuKind : uint8_t { MenuNone = 0, MenuNewChannel, MenuChannelOps, MenuRadioPreset, MenuPathHash, MenuAdvert, MenuNewContact };
  enum InputKind : uint8_t { InHashtag = 0, InPrivate = 1, InLink = 2, InName, InRadio, InTxPower, InZone, InDateTime, InLogin, InCommand, InContactLink, InKeyName, InKey };
  void buildRepeaterPage();
  void buildContactPage();
  void buildHeardPage();
  void heardPageOpen(size_t row);
  void autoaddToggle(uint8_t bit);  // flip one auto-add bit on the radio
  void contactPageOpen(size_t row);
  enum CpRow : uint8_t { CpInfo, CpMain, CpFavorite, CpShareQr, CpShareNearby, CpResetPath, CpRemove };
  void handleWizardKey(const input::KeyEvent& key);
  void wizardApply();  // applies the current step's choice before moving on
  bool isEmojiKey(const input::KeyEvent& k) const { return k.opt || (k.fn && (k.ch == 'e' || k.ch == 'E')); }
  void openPicker();
  void handlePickerKey(const input::KeyEvent& key);
  void pickerInsert();  // inserts the picked item into the field it came from
  bool insertText(const char* s);  // into the current target field; false when full
  void checkNewMentions();
  void buildRadar();
  void handleRadarKey(const input::KeyEvent& key);
  void openRepeaterPage(const model::Contact& c);
  size_t unitsRow() const { return soundRow() + (sound_level_ ? 1 : 0); }
  void handleConsoleKey(input::Action a, const input::KeyEvent& key);
  void consoleFollow();
  void repeaterPageOpen(size_t row);
  enum TimeRow : uint8_t { TrNone, TrClock, TrSetTime, TrZone, TrDst, TrFormat };
  TimeRow timeRowAt(size_t row) const;
  size_t timeBase() const { return unitsRow() + (metric_ ? 1 : 0); }
  void timeOpen(TimeRow r);
  enum ConfirmKind : uint8_t { ConfirmLeave = 0, ConfirmName, ConfirmRadio, ConfirmRemoveContact };

  model::Store& store_;
  SendFn send_;
  const ChannelActions* actions_ = nullptr;
  const SettingsActions* settings_ = nullptr;
  DisplaySettings* display_ = nullptr;
  const gps::Fix* gps_fix_ = nullptr;
  uint8_t* sound_level_ = nullptr;
  const RepeaterActions* rpt_actions_ = nullptr;
  bool rpt_open_ = false;
  // Contacts tab state.
  const ContactActions* contact_actions_ = nullptr;
  // MeshFox companion state.
  pet::Pet* pet_ = nullptr;
  void (*pet_changed_)() = nullptr;
  bool in_fox_ = false;
  bool fox_idle_ = false;
  bool fox_stats_ = false;
  FoxAction fox_action_ = FoxAction::None;
  uint32_t fox_action_ms_ = 0;
  uint32_t last_key_ms_ = 0;
  void handleFoxKey(const input::KeyEvent& key);
  int localHour() const;
  bool cp_open_ = false;
  bool hd_open_ = false;      // "Heard, not added" page
  int cl_heard_row_ = -1;     // row of the "Heard, not added" entry, -1 when none
  uint8_t cp_key_[32] = {};
  uint8_t cp_filter_ = CfAll;
  // Wizard state.
  uint8_t wz_steps_[kWizMaxSteps] = {};
  size_t wz_count_ = 0;
  size_t wz_index_ = 0;
  size_t wz_opt_ = 0;
  char wz_name_[kNameMaxUi] = {};
  size_t wz_name_len_ = 0;
  void (*wz_on_done_)() = nullptr;
  // Emoji picker state.
  enum PickTarget : uint8_t { PtDraft, PtInput, PtConsole };
  uint8_t picker_target_ = PtDraft;
  Mode picker_prev_mode_ = Mode::Normal;
  enum PickKind : uint8_t { PkMentions, PkRecent, PkEmoji };
  struct PickGroup { uint8_t kind; uint8_t idx; };
  PickGroup picker_groups_[12] = {};
  size_t picker_group_count_ = 0;
  size_t picker_group_ = 0;
  size_t picker_pos_ = 0;
  uint32_t recent_[kRecentMax] = {};
  size_t recent_count_ = 0;
  char mention_names_[kMentionMax][kNameMaxUi] = {};
  mutable char suggest_[kNameMaxUi] = {};   // mentionSuggestion() result
  mutable size_t suggest_from_ = 0;         // draft index of the '@' it replaces
  mutable char hint_buf_[64] = {};
  void completeMention();
  size_t mention_count_ = 0;
  uint32_t seen_incoming_ = 0;
  bool seen_incoming_init_ = false;
  const int32_t* self_pos_ = nullptr;
  uint8_t* metric_ = nullptr;
  void (*units_changed_)() = nullptr;
  bool in_radar_ = false;
  RadarTarget radar_[model::kMaxContacts] = {};
  size_t radar_count_ = 0;
  size_t radar_sel_ = 0;
  uint8_t radar_sel_key_[6] = {};  // keeps the selection across rebuilds
  bool radar_sel_valid_ = false;
  float radar_range_ = 1609.344f;
  bool radar_auto_ = true;
  uint8_t radar_filter_ = RfAll;
  bool in_console_ = false;
  char console_draft_[kConsoleMax + 1] = {};
  size_t console_len_ = 0;
  size_t console_scroll_ = 0;
  bool console_follow_ = true;
  uint8_t rpt_key_[32] = {};
  char rpt_name_[kTitleMax] = {};
  enum RptRow : uint8_t { RrInfo, RrLogin, RrStatus, RrCommand, RrQuick0 };  // quick commands follow when admin
  tz::TimeSettings* time_ = nullptr;
  const TimeHooks* time_hooks_ = nullptr;
  void (*sound_changed_)() = nullptr;
  Sound pending_sound_ = Sound::None;
  size_t soundRow() const { return display_ ? 9 : 6; }
  const GpsActions* gps_actions_ = nullptr;
  power::Settings* power_ = nullptr;
  void (*power_changed_)() = nullptr;
  bool gps_sleeping_ = false;
  int batt_mv_ = -1;  // -1: not measured yet (no Setup line)
  int batt_step_ = 0;
  uint8_t batt_charge_ = 0;
  void (*display_changed_)() = nullptr;
  int edit_role_ = 0;
  Mode mode_ = Mode::Normal;

  int tab_ = 0;
  bool in_chat_ = false;
  bool typing_ = false;
  bool help_ = false;
  bool dirty_ = true;

  Row rows[kMaxRows];
  model::ConvId row_conv[kMaxRows];  // conversation each row opens (Chats/Contacts)
  bool row_actionable[kMaxRows];     // true for rows Open acts on
  size_t row_count = 0;
  size_t highlight_ = 0;

  model::ConvId chat_conv_ = {};
  char chat_title[kTitleMax] = {0};
  const model::Message* chat_[model::kMaxMessages];
  size_t chat_count_ = 0;
  size_t chat_top_ = 0;

  char draft_[kDraftMax + 1] = {0};
  size_t draft_len_ = 0;
  model::ConvId draft_conv_ = {};  // conversation the saved draft belongs to
  bool has_draft_conv_ = false;

  bool transmit_on_ = false;
  bool transmit_confirm_ = false;  // first Enter seen, waiting for the second
  const proto::SelfInfo* self_info_ = nullptr;
  proto::SelfInfo self_info_copy_ = {};

  const char* status_ = "";
  uint32_t now_ms_ = 0;     // last tick() time
  uint32_t status_ms_ = 0;  // when status_ was set

  // Overlay state (only meaningful while mode_ != Normal).
  char menu_title_[kTitleMax] = {0};
  static constexpr size_t kMenuItemsMax = 5;
  const char* menu_items_[kMenuItemsMax] = {nullptr};
  // Join with a secret key: the name typed first, and the key when it came from a message.
  char key_name_[32] = {0};
  uint8_t key_[16] = {0};
  bool key_known_ = false;
  char key_prompt_[64] = {0};
  void joinFromMessage();
  void finishChannelAdd(int r, uint8_t kind);
  size_t menu_count_ = 0;
  size_t menu_index_ = 0;
  uint8_t menu_kind_ = MenuNone;
  uint8_t menu_channel_idx_ = 0;  // channel the ChannelOps menu belongs to

  const char* input_prompt_ = "";
  char input_text_[kInputMax + 1] = {0};
  size_t input_len_ = 0;
  uint8_t input_kind_ = 0;  // 0 hashtag, 1 private, 2 link

  char confirm_text_[kTitleMax + 40] = {0};
  char share_name_[kTitleMax] = {0};
  char share_text_[kShareTextMax] = {0};
  bool waiting_ = false;  // a channel or settings change is pending; one at a time
  bool waiting_settings_ = false;  // the pending change is a settings change
  uint8_t confirm_kind_ = ConfirmLeave;
  char pend_name_[32] = {0};       // rename waiting for Confirm
  uint32_t pend_freq_khz_ = 0, pend_bw_hz_ = 0;  // radio change waiting for Confirm
  uint8_t pend_sf_ = 0, pend_cr_ = 0;
};

}  // namespace ui
}  // namespace cm