// MeshFox: tab UI (Chats/Contacts/Repeaters/GPS/Setup) over the
// MeshCore engine and the companion client, both talking through the loopback
// link. Without a Cap LoRa-1262 only a minimal screen is drawn.

#include <Arduino.h>
#include <string.h>
#include <M5Cardputer.h>
#include <M5GFX.h>
#include <SPIFFS.h>
#include <Preferences.h>
#include <nvs.h>
#include <Mesh.h>
#include "MyMesh.h"
#include <target.h>
#include <transport/LoopbackInterface.h>
#include <esp_random.h>
#include <esp_system.h>
#include <core/tz.h>
#include <gps/nmea.h>
#include <gps/cas.h>
#include <core/power.h>
#include <core/charge_detect.h>
#include <input/keymap.h>
#include <input/key_tracker.h>
#include <model/channels.h>
#include <model/store.h>
#include <model/passwords.h>
#include <model/favorites.h>
#include <core/contact_link.h>
#include <core/utf8.h>
#include <core/batt_filter.h>
#include <pet/pet.h>
#include <proto/client.h>
#include <ui/app.h>
#include <ui/render.h>
#include <ui/theme.h>
#include <ui/strings.h>

// --- Settings storage -----------------------------------------------------------
// All settings live in NVS namespace "meshfox". Builds before v0.11 used the
// project's old name "cardmesh"; migrateNvs() copies those keys over once at
// boot so updating keeps every setting, then erases the old namespace.
static constexpr const char* kNvs = "meshfox";
static constexpr const char* kNvsOld = "cardmesh";

static bool copyNvsKey(nvs_handle_t src, nvs_handle_t dst, const nvs_entry_info_t& e) {
  const char* k = e.key;
  switch (e.type) {
    case NVS_TYPE_U8:  { uint8_t v;  return nvs_get_u8(src, k, &v) == ESP_OK && nvs_set_u8(dst, k, v) == ESP_OK; }
    case NVS_TYPE_I8:  { int8_t v;   return nvs_get_i8(src, k, &v) == ESP_OK && nvs_set_i8(dst, k, v) == ESP_OK; }
    case NVS_TYPE_U16: { uint16_t v; return nvs_get_u16(src, k, &v) == ESP_OK && nvs_set_u16(dst, k, v) == ESP_OK; }
    case NVS_TYPE_I16: { int16_t v;  return nvs_get_i16(src, k, &v) == ESP_OK && nvs_set_i16(dst, k, v) == ESP_OK; }
    case NVS_TYPE_U32: { uint32_t v; return nvs_get_u32(src, k, &v) == ESP_OK && nvs_set_u32(dst, k, v) == ESP_OK; }
    case NVS_TYPE_I32: { int32_t v;  return nvs_get_i32(src, k, &v) == ESP_OK && nvs_set_i32(dst, k, v) == ESP_OK; }
    case NVS_TYPE_U64: { uint64_t v; return nvs_get_u64(src, k, &v) == ESP_OK && nvs_set_u64(dst, k, v) == ESP_OK; }
    case NVS_TYPE_I64: { int64_t v;  return nvs_get_i64(src, k, &v) == ESP_OK && nvs_set_i64(dst, k, v) == ESP_OK; }
    case NVS_TYPE_STR: {
      size_t n = 0;
      if (nvs_get_str(src, k, nullptr, &n) != ESP_OK || n == 0) return false;
      char* buf = (char*)malloc(n);
      if (!buf) return false;
      bool ok = nvs_get_str(src, k, buf, &n) == ESP_OK && nvs_set_str(dst, k, buf) == ESP_OK;
      free(buf);
      return ok;
    }
    case NVS_TYPE_BLOB: {
      size_t n = 0;
      if (nvs_get_blob(src, k, nullptr, &n) != ESP_OK) return false;
      void* buf = malloc(n ? n : 1);
      if (!buf) return false;
      bool ok = nvs_get_blob(src, k, buf, &n) == ESP_OK && nvs_set_blob(dst, k, buf, n) == ESP_OK;
      free(buf);
      return ok;
    }
    default: return false;
  }
}

static void migrateNvs() {
  // Nothing stored under the old name (new device, or already moved): done.
  nvs_iterator_t it = nvs_entry_find("nvs", kNvsOld, NVS_TYPE_ANY);
  if (!it) return;
  nvs_handle_t src, dst;
  if (nvs_open(kNvsOld, NVS_READWRITE, &src) != ESP_OK) {
    nvs_release_iterator(it);
    return;
  }
  if (nvs_open(kNvs, NVS_READWRITE, &dst) != ESP_OK) {
    nvs_release_iterator(it);
    nvs_close(src);
    return;
  }
  bool all_ok = true;
  int moved = 0;
  while (it) {
    nvs_entry_info_t e;
    nvs_entry_info(it, &e);
    if (copyNvsKey(src, dst, e)) moved++;
    else all_ok = false;
    it = nvs_entry_next(it);  // returns NULL (and frees) after the last entry
  }
  all_ok = all_ok && nvs_commit(dst) == ESP_OK;
  nvs_close(dst);
  // Erase the old namespace only when every key made it across; otherwise
  // keep it so the next boot tries again.
  if (all_ok) {
    nvs_erase_all(src);
    nvs_commit(src);
  }
  nvs_close(src);
  Serial.printf("[boot] settings moved to \"%s\": %d keys%s\n", kNvs, moved, all_ok ? "" : " (some failed, will retry)");
}

// The UI builds its lists on the stack; the default 8 KB loop stack is too tight.
SET_LOOP_TASK_STACK_SIZE(24 * 1024);

/* GLOBAL OBJECTS (same order and shapes as MeshCore's companion_radio example) */
StdRNG fast_rng;
SimpleMeshTables tables;
DataStore store(SPIFFS, rtc_clock);
MyMesh the_mesh(radio_driver, fast_rng, rtc_clock, tables, store);
LoopbackInterface loopback;
M5Canvas canvas(&M5Cardputer.Display);

bool mesh_running = false;

// FrameLink over the loopback queues: the client writes frames to the engine
// side and reads its replies back.
struct LoopbackLink : cm::proto::FrameLink {
  bool send(const uint8_t* f, size_t len) override { return loopback.uiSend(f, len); }
  size_t receive(uint8_t* out) override { return loopback.uiReceive(out); }
};

static LoopbackLink lb_link;
static cm::model::Store g_store;
// Theme, text size and custom colors; saved in NVS ("meshfox"/"display").
static cm::ui::DisplaySettings g_display = cm::ui::defaults();

static void loadDisplay() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;  // namespace not created yet: defaults
  uint8_t buf[128];
  size_t n = p.getBytesLength("display");
  if (n > 0 && n <= sizeof(buf) && p.getBytes("display", buf, n) == n) {
    cm::ui::DisplaySettings d;
    if (cm::ui::deserialize(buf, n, d)) g_display = d;
  }
  p.end();
}

static void saveDisplay() {
  uint8_t buf[128];
  size_t n = cm::ui::serialize(g_display, buf, sizeof(buf));
  if (n == 0) return;
  Preferences p;
  if (!p.begin(kNvs, false)) return;
  p.putBytes("display", buf, n);
  p.end();
}

// --- Sound: UI tones on the Cardputer speaker --------------------------------
// Level 0 = Off, 1 = Low, 2 = High. Saved in NVS ("meshfox"/"sound").
static uint8_t g_sound_level = 1;

static void loadSound() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;
  g_sound_level = p.getUChar("sound", 1);
  p.end();
  if (g_sound_level > 2) g_sound_level = 2;
}

static void saveSound() {
  Preferences p;
  if (!p.begin(kNvs, false)) return;
  p.putUChar("sound", g_sound_level);
  p.end();
}

// --- Radar ------------------------------------------------------------------
// Our advert position (fallback center when there is no GPS fix) and the
// distance units (0 = miles/feet, 1 = km/m; NVS "meshfox"/"units").
static int32_t g_self_pos[2] = {0, 0};
static uint8_t g_metric = 0;

static void loadUnits() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;
  g_metric = p.getUChar("units", 0) ? 1 : 0;
  p.end();
}

static void saveUnits() {
  Preferences p;
  if (!p.begin(kNvs, false)) return;
  p.putUChar("units", g_metric);
  p.end();
}

// --- Contacts: favourites and management actions --------------------------------
// v0.7 kept favourites in NVS ("meshfox"/"favs"); they now live in the radio's
// contact flags (the engine never overwrites a favourite when the list is full).
// The old list is read once and moved over by migrateFavs().
static cm::model::Favorites g_favs;

static void loadFavs() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;
  uint8_t buf[5 + cm::model::kFavMax * 6];
  size_t n = p.getBytesLength("favs");
  if (n > 0 && n <= sizeof(buf) && p.getBytes("favs", buf, n) == n) g_favs.deserialize(buf, n);
  p.end();
}



// --- First-run setup -----------------------------------------------------------
// NVS "meshfox"/"setup_done" = 1 once the wizard has been finished.
static bool g_setup_done = false;

static void loadSetupDone() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;
  g_setup_done = p.getUChar("setup_done", 0) != 0;
  p.end();
}

// --- Transmit switch (NVS "meshfox"/"tx_on"): kept across power cycles --------
static bool g_tx_saved = false;

static void loadTransmit() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;
  g_tx_saved = p.getUChar("tx_on", 0) != 0;
  p.end();
}

static void saveTransmitIfChanged(bool on) {
  if (on == g_tx_saved) return;
  g_tx_saved = on;
  Preferences p;
  if (!p.begin(kNvs, false)) return;
  p.putUChar("tx_on", on ? 1 : 0);
  p.end();
}

// --- Message history (SPIFFS /mf_hist): survives restarts -------------------------
// Written 2 s after the last change (a burst of messages is one write), to a
// temp file that then replaces the old one. 10 s was too long: a message sent
// right before switching off was lost.
static constexpr const char* kHistPath = "/mf_hist";
static constexpr const char* kHistTmp = "/mf_hist.tmp";
static constexpr uint32_t kHistDelayMs = 2000;
static uint32_t g_hist_saved_counter = 0;
static uint32_t g_hist_seen_counter = 0;
static uint32_t g_hist_change_ms = 0;

static bool histWrite(void* ctx, const void* d, size_t n) { return ((File*)ctx)->write((const uint8_t*)d, n) == n; }
static bool histRead(void* ctx, void* d, size_t n) { return ((File*)ctx)->read((uint8_t*)d, n) == (int)n; }

static void loadHistory() {
  File f = SPIFFS.open(kHistPath, FILE_READ);
  if (!f) {
    Serial.println("[boot] no saved history");
    return;
  }
  const size_t bytes = f.size();
  const bool ok = g_store.loadHistory(histRead, &f);
  f.close();
  Serial.printf("[boot] history %s (%u bytes)\n", ok ? "loaded" : "ignored (old or damaged)", (unsigned)bytes);
  g_hist_saved_counter = g_hist_seen_counter = g_store.history_counter;
}

static void saveHistoryIfDue() {
  const uint32_t c = g_store.history_counter;
  if (c != g_hist_seen_counter) {  // changed again: wait for things to settle
    g_hist_seen_counter = c;
    g_hist_change_ms = millis();
    return;
  }
  if (c == g_hist_saved_counter || millis() - g_hist_change_ms < kHistDelayMs) return;
  File f = SPIFFS.open(kHistTmp, FILE_WRITE);
  if (!f) return;
  const bool ok = g_store.saveHistory(histWrite, &f);
  f.close();
  bool renamed = false;
  if (ok) {
    SPIFFS.remove(kHistPath);
    renamed = SPIFFS.rename(kHistTmp, kHistPath);
  }
  Serial.printf("[hist] save %s\n", ok && renamed ? "ok" : "FAILED");
  g_hist_saved_counter = c;  // on a write error, try again after the next change
}

static void saveSetupDone() {
  g_setup_done = true;
  Preferences p;
  if (!p.begin(kNvs, false)) return;
  p.putUChar("setup_done", 1);
  p.end();
}

// A tune is a short sequence of notes. playTune() copies one into the queue;
// pumpSound() below plays it note by note while the speaker is idle.
struct Note {
  uint16_t hz;
  uint16_t ms;
};

static const Note kTuneSelect[] = {{2000, 12}};
static const Note kTuneSend[] = {{1200, 40}, {1800, 60}};
static const Note kTuneReceive[] = {{1500, 60}, {2200, 90}};
static const Note kTuneFail[] = {{400, 150}};
static const Note kTuneMention[] = {{1800, 50}, {2400, 50}, {3000, 110}};  // someone @mentioned us

static Note g_tune_queue[8];
static uint8_t g_tune_len = 0;
static uint8_t g_tune_pos = 0;

static void playTune(const Note* notes, uint8_t n) {
  if (n > sizeof(g_tune_queue) / sizeof(Note)) n = sizeof(g_tune_queue) / sizeof(Note);
  memcpy(g_tune_queue, notes, sizeof(Note) * n);
  g_tune_len = n;
  g_tune_pos = 0;
}

static void pumpSound() {
  if (g_sound_level == 0) {
    g_tune_len = 0;  // sound off: drop the queue, play nothing
    g_tune_pos = 0;
    return;
  }
  if (g_tune_pos >= g_tune_len) return;
  if (M5Cardputer.Speaker.isPlaying()) return;
  const Note& n = g_tune_queue[g_tune_pos++];
  M5Cardputer.Speaker.setVolume(g_sound_level == 1 ? 70 : 180);
  M5Cardputer.Speaker.tone(n.hz, n.ms);
}

// Time zone and clock settings; saved in NVS ("meshfox"/"time").
static cm::tz::TimeSettings g_time = cm::tz::defaults();

static void loadTime() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;  // namespace not created yet: defaults
  uint8_t buf[32];
  size_t n = p.getBytesLength("time");
  if (n > 0 && n <= sizeof(buf) && p.getBytes("time", buf, n) == n) {
    cm::tz::TimeSettings t;
    if (cm::tz::deserialize(buf, n, t)) g_time = t;
  }
  p.end();
}

static void saveTime() {
  uint8_t buf[32];
  size_t n = cm::tz::serialize(g_time, buf, sizeof(buf));
  if (n == 0) return;
  Preferences p;
  if (!p.begin(kNvs, false)) return;
  p.putBytes("time", buf, n);
  p.end();
}

// GPS on the Cap LoRa-1262: UART, GPS TX -> G15 (our RX), our TX G13 -> GPS RX,
// 115200 8N1 by default (M5 docs for the ATGM336H-6N on this Cap).
static constexpr int kGpsRx = 15;
static constexpr int kGpsTx = 13;
static constexpr uint32_t kGpsBaud = 115200;
static cm::gps::NmeaParser g_gps;
static cm::gps::Fix g_gps_fix;
static uint32_t nowMs() { return millis(); }

// --- Battery saving (NVS "meshfox"/"gps_mode" + "scr_off") ------------------
// cm::power::Manager decides screen brightness and whether the GPS should be
// awake. The AT6668 has no power pin and no wake command: $PCAS12,<s> puts it
// in standby for s seconds, after which it wakes by itself. We use short 60 s
// chunks and send it back to sleep whenever it speaks while it should be off,
// so opening the GPS tab wakes it within a minute.
static cm::power::Manager g_power;
static cm::ChargeDetector g_charge;
static cm::power::Settings g_power_set = cm::power::defaults();
static uint8_t g_full_bright = 128;  // read from the display at boot
static uint32_t g_last_key_ms = 0;
// CPU speed follows the screen: full speed while the screen is on (bright or
// dim), 80 MHz only while it is off. Running the UI at 80 MHz made screen
// changes visibly slow. UART/SPI clocks (GPS, LoRa) do not change.
static constexpr uint32_t kCpuFastMhz = 240;
static constexpr uint32_t kCpuSlowMhz = 80;
static void setCpuFast(bool fast) {
  static int cur = -1;
  if (cur == (int)fast) return;
  cur = fast;
  setCpuFrequencyMhz(fast ? kCpuFastMhz : kCpuSlowMhz);
}
static constexpr const char* kGpsStandby = "PCAS12,60";
static constexpr const char* kGpsOnlyGgaRmc = "PCAS03,1,0,0,0,1,0,0,0,0,0,,,0,0";

static void gpsSend(const char* body) {
  char line[64];
  if (!cm::gps::buildSentence(body, line, sizeof(line))) return;
  Serial1.print(line);
  Serial1.print("\r\n");
}

static void loadPower() {
  Preferences p;
  if (p.begin(kNvs, true)) {
    g_power_set.gps_mode = p.getUChar("gps_mode", cm::power::GpsPowerSave);
    g_power_set.screen_off_min = p.getUChar("scr_off", 10);
    p.end();
  }
  if (g_power_set.gps_mode > cm::power::GpsOff) g_power_set.gps_mode = cm::power::GpsPowerSave;
  const uint8_t m = g_power_set.screen_off_min;
  if (m != 0 && m != 1 && m != 2 && m != 5 && m != 10) g_power_set.screen_off_min = 10;
  g_power.setSettings(g_power_set);
}

static void savePower() {
  g_power.setSettings(g_power_set);
  Preferences p;
  if (!p.begin(kNvs, false)) return;
  p.putUChar("gps_mode", g_power_set.gps_mode);
  p.putUChar("scr_off", g_power_set.screen_off_min);
  p.end();
}
static cm::proto::CompanionClient client(lb_link, g_store, nowMs);

// Routes an App send to the client: channel text by index, direct text by
// pubkey prefix.
static bool sendFn(const cm::model::ConvId& conv, const char* text);

static cm::ui::App app(g_store, sendFn);

// --- MeshFox companion (NVS "meshfox"/"pet" + "pet_food") -------------------------
// Saved 5 s after the last change, so a run of pats is one flash write.
static cm::pet::Pet g_pet;
static uint32_t g_pet_change_ms = 0;
static bool g_pet_save_due = false;

static void loadPet() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;
  uint8_t buf[cm::pet::Pet::kBlobSize];
  if (p.getBytesLength("pet") == sizeof(buf) && p.getBytes("pet", buf, sizeof(buf)) == sizeof(buf))
    g_pet.deserialize(buf, sizeof(buf));
  g_pet.food_enabled = p.getUChar("pet_food", 1) != 0;
  p.end();
}

static void petChanged() {
  g_pet_save_due = true;
  g_pet_change_ms = millis();
}

static void savePetIfDue() {
  if (g_pet.dirty) petChanged();
  g_pet.dirty = false;
  if (!g_pet_save_due || millis() - g_pet_change_ms < 5000) return;
  uint8_t buf[cm::pet::Pet::kBlobSize];
  const size_t n = g_pet.serialize(buf, sizeof(buf));
  Preferences p;
  if (n && p.begin(kNvs, false)) {
    p.putBytes("pet", buf, n);
    p.putUChar("pet_food", g_pet.food_enabled ? 1 : 0);
    p.end();
  }
  g_pet_save_due = false;
}

static uint32_t petClock() {
  const uint32_t n = client.nowUnix();
  return n > 1704067200u ? n : 0;  // 0 until the clock is set
}

// Mesh activity feeds the fox: new messages, new contacts, repeater logins.
// (Sends and adverts are counted where they start.)
static void petWatchMesh() {
  const uint32_t now = petClock();
  static uint32_t seen_incoming = 0;
  uint32_t fresh = g_store.incoming_counter - seen_incoming;
  seen_incoming = g_store.incoming_counter;
  if (fresh > 20) fresh = 20;
  while (fresh--) g_pet.event(cm::pet::Event::MsgReceived, now);
  static bool have_base = false;
  static size_t contacts = 0;
  if (client.isReady()) {
    const size_t n = g_store.contactCount();
    if (!have_base) {  // the list loaded at start-up is not "new"
      have_base = true;
      contacts = n;
    }
    for (size_t i = contacts; i < n; i++) g_pet.event(cm::pet::Event::ContactAdded, now);
    contacts = n;
  }
  static uint8_t last_session = 0;
  const uint8_t st = (uint8_t)g_store.session.state;
  if (st != last_session && g_store.session.state == cm::model::Session::LoggedIn)
    g_pet.event(cm::pet::Event::RepeaterLogin, now);
  last_session = st;
  static uint32_t next_tick = 0;
  if ((int32_t)(millis() - next_tick) >= 0) {
    next_tick = millis() + 60000;
    g_pet.tick(now);
  }
}

static bool sendFn(const cm::model::ConvId& conv, const char* text) {
  uint32_t t = rtc_clock.getCurrentTime();
  const bool ok = conv.kind == cm::model::ConvChannel ? client.sendChannelText(conv.idx, text, t)
                                                      : client.sendDirectText(conv.prefix, text, t);
  if (ok) g_pet.event(cm::pet::Event::MsgSent, petClock());
  return ok;
}

// --- ChannelActions wiring: the ui::App overlays call these ----------------------
static void rng_fill(uint8_t* d, size_t n) { esp_fill_random(d, n); }

static int act_add_private(const char* name) {
  return cm::model::addPrivateChannel(g_store, client, name, rng_fill);
}

static int act_join_hashtag(const char* name) {
  return cm::model::joinHashtag(g_store, client, name);
}

static int act_join_link(const char* text) {
  return cm::model::joinFromLink(g_store, client, text);
}

static int act_join_key(const char* name, const uint8_t key[16]) {
  return cm::model::joinWithKey(g_store, client, name, key);
}

static bool act_leave(uint8_t idx) { return client.removeChannel(idx); }

static size_t act_share(uint8_t idx, char* out, size_t cap) {
  return cm::model::shareLink(g_store, idx, out, cap);
}

static uint8_t act_op_result() {
  using R = cm::proto::CompanionClient::OpStatus::Result;
  switch (client.lastOp().result) {
    case R::None: return 0;     // ui::OpResult::None
    case R::Pending: return 1;  // ui::OpResult::Pending
    case R::Ok: return 2;       // ui::OpResult::Ok
    case R::Failed: return 3;   // ui::OpResult::Failed
  }
  return 0;
}

// Setup tab actions: each starts one change on the engine; the result comes
// back through act_op_result like the channel changes.
static bool set_name(const char* n) { return client.setNodeName(n); }
static bool set_radio(uint32_t f, uint32_t b, uint8_t sf, uint8_t cr) { return client.setRadio(f, b, sf, cr); }
static bool set_tx_power(int8_t dbm) { return client.setTxPower(dbm); }
static bool set_path_hash(uint8_t mode) { return client.setPathHashMode(mode); }
static bool send_advert(bool flood) {
  const bool ok = client.sendAdvert(flood);
  if (ok) g_pet.event(cm::pet::Event::AdvertSent, petClock());
  return ok;
}
static const cm::proto::DeviceInfo* device_info() { return client.deviceInfo(); }

static const cm::ui::ChannelActions g_channel_actions = {
    act_add_private, act_join_hashtag, act_join_link, act_leave, act_share, act_op_result,
    act_join_key};

static const cm::ui::SettingsActions g_settings_actions = {
    set_name, set_radio, set_tx_power, set_path_hash, send_advert, act_op_result, device_info};

// GPS time "now": the last time the GPS sent, plus the seconds since it
// arrived. The stored fix can be seconds old (the GPS tab refreshes every 2 s)
// or minutes old while power save has the GPS asleep, and the radio refuses a
// clock time earlier than its own, so always send the up-to-date value.
static uint32_t g_gps_time = 0;     // last UTC time the GPS reported
static uint32_t g_gps_time_ms = 0;  // millis() when it arrived
static uint32_t gpsTimeNow() {
  if (g_gps_time < 1704067200u) return 0;
  return g_gps_time + (millis() - g_gps_time_ms) / 1000;
}

// GPS tab actions.
static bool gps_set_clock(uint32_t) {
  const uint32_t t = gpsTimeNow();
  return t != 0 && client.setClock(t);
}
static bool gps_set_location(int32_t lat, int32_t lon) { return client.setLocation(lat, lon); }
static const cm::ui::GpsActions g_gps_actions = {gps_set_clock, gps_set_location};

// Contacts tab actions.
static bool ca_remove(const uint8_t k[32]) { return client.removeContact(k); }
static bool ca_reset(const uint8_t k[32]) { return client.resetPath(k); }
static bool ca_share(const uint8_t k[32]) { return client.shareContact(k); }
static uint8_t ca_add_link(const char* url) {
  cm::contact_link::Link l;
  if (!cm::contact_link::parse(url, l)) return 1;
  l.name[cm::utf8::fitBytes(l.name, 31)] = 0;  // MeshCore names hold 31 bytes; don't split a character
  return client.addContact(l.pub, l.type, l.name) ? 0 : 2;
}
static bool ca_link_for(const uint8_t* k, char* out, size_t cap) {
  if (!k) {  // our own contact
    const cm::proto::SelfInfo* si = client.selfInfo();
    return si && cm::contact_link::format(si->node_name, si->pub_key, 1, out, cap) > 0;
  }
  const cm::model::Contact* c = g_store.contactByPrefix(k);
  return c && cm::contact_link::format(c->name, c->pub_key, c->type ? c->type : 1, out, cap) > 0;
}
static bool ca_manual(bool m) { return client.setManualAdd(m); }
static bool ca_favorite(const uint8_t k[32], bool on) { return client.setFavorite(k, on); }
static bool ca_autoadd(uint8_t* cfg, uint8_t* hops) {
  if (!client.hasAutoAdd()) return false;
  *cfg = client.autoAddConfig();
  *hops = client.autoAddMaxHops();
  return true;
}
static bool ca_set_autoadd(uint8_t cfg, uint8_t hops) { return client.setAutoAdd(cfg, hops); }
static bool ca_add(const uint8_t k[32], uint8_t type, const char* name) {
  char n[32];
  snprintf(n, sizeof(n), "%s", name);
  n[cm::utf8::fitBytes(n, 31)] = 0;
  return client.addContact(k, type, n);
}
static const cm::ui::ContactActions g_contact_actions = {
    ca_remove, ca_reset, ca_share, ca_add_link, ca_link_for, ca_manual,
    ca_favorite, ca_autoadd, ca_set_autoadd, ca_add};

// Moves v0.7 favourites (NVS) onto the radio, a few per loop, then drops the
// NVS copy. Runs only while the UI is not waiting on a change of its own.
static void migrateFavs(bool ui_waiting) {
  static bool done = false;
  if (done || !client.isReady() || ui_waiting) return;
  if (g_favs.count > 0) {
    for (size_t i = 0; i < cm::model::kMaxContacts; i++) {
      const cm::model::Contact& c = g_store.contact(i);
      if (!c.used || !g_favs.has(c.pub_key)) continue;
      if (!c.favorite() && !client.setFavorite(c.pub_key, true)) return;  // queue full: next loop
      g_favs.set(c.pub_key, false);
    }
  }
  Preferences p;
  if (p.begin(kNvs, false)) {
    if (p.isKey("favs")) p.remove("favs");
    p.end();
  }
  done = true;
}

// Repeaters tab: login, status and remote commands for one repeater at a time.
// Passwords that log in successfully are remembered (NVS "meshfox"/"rptpw").
static cm::model::PasswordBook g_pw_book;
static uint8_t g_pending_pw_prefix[6];
static char g_pending_pw[cm::model::kPwMax + 1];
static bool g_pending_pw_set = false;

static void loadPasswords() {
  Preferences p;
  if (!p.begin(kNvs, true)) return;
  uint8_t buf[200];
  size_t n = p.getBytesLength("rptpw");
  if (n > 0 && n <= sizeof(buf) && p.getBytes("rptpw", buf, n) == n) g_pw_book.deserialize(buf, n);
  p.end();
}

static void savePasswords() {
  uint8_t buf[200];
  size_t n = g_pw_book.serialize(buf, sizeof(buf));
  if (n == 0) return;
  Preferences p;
  if (!p.begin(kNvs, false)) return;
  p.putBytes("rptpw", buf, n);
  p.end();
}

static bool rpt_login(const uint8_t k[32], const char* pw) {
  if (!client.repeaterLogin(k, pw)) return false;
  memcpy(g_pending_pw_prefix, k, 6);
  snprintf(g_pending_pw, sizeof(g_pending_pw), "%s", pw ? pw : "");
  g_pending_pw_set = true;
  return true;
}
static const char* rpt_saved_password(const uint8_t k[32]) { return g_pw_book.find(k); }

// After a login attempt resolves: remember the password if it worked.
static void checkPendingPassword() {
  if (!g_pending_pw_set) return;
  const cm::model::Session& se = g_store.session;
  if (!se.matches(g_pending_pw_prefix)) {
    g_pending_pw_set = false;
    return;
  }
  if (se.state == cm::model::Session::LoggingIn) return;
  if (se.state == cm::model::Session::LoggedIn && g_pw_book.remember(g_pending_pw_prefix, g_pending_pw))
    savePasswords();
  g_pending_pw_set = false;
  memset(g_pending_pw, 0, sizeof(g_pending_pw));
}
static bool rpt_status(const uint8_t k[32]) { return client.repeaterStatus(k); }
static bool rpt_command(const uint8_t k[32], const char* c) { return client.repeaterCommand(k, c); }
static const cm::ui::RepeaterActions g_rpt_actions = {rpt_login, rpt_status, rpt_command, rpt_saved_password};

// Time hooks for the Setup "Time" rows: save on change, set the device clock,
// report the current device time (0 when unknown).
static uint32_t time_now_utc() {
  uint32_t n = client.nowUnix();
  return n > 1704067200u ? n : 0;
}
static bool time_set_clock(uint32_t u) { return client.setClock(u); }
static const cm::ui::TimeHooks g_time_hooks = {saveTime, time_set_clock, time_now_utc};

void setup() {
  Serial.begin(115200);
  board.begin();
  Serial.printf("[boot] MeshFox board=%s cap=%d\n", board.kindName(), (int)board.hasCap());
  migrateNvs();  // before any settings are read
  loadDisplay();
  // Start screen while the radio comes up (at least kSplashMs on screen).
  canvas.createSprite(240, 135);
  const uint32_t splash_start = millis();
  cm::ui::renderSplash(canvas, g_display, strings::splash_starting);
  canvas.pushSprite(0, 0);
  app.setDisplay(&g_display, saveDisplay);
  loadSound();
  app.setSoundLevel(&g_sound_level, saveSound);
  loadUnits();
  app.setUnits(&g_metric, saveUnits);
  app.setSelfPosition(g_self_pos);
  loadTime();
  app.setTime(&g_time, &g_time_hooks);
  loadSetupDone();
  loadTransmit();
  loadPet();
  app.setPet(&g_pet, petChanged);
  loadPower();
  app.setPower(&g_power_set, savePower);
  {
    const uint8_t b = M5Cardputer.Display.getBrightness();
    if (b > 0) g_full_bright = b;
  }
  app.setTransmitOn(g_tx_saved);
  loadFavs();
  app.setWizardDone(saveSetupDone);

  if (board.hasCap()) {
    bool rok = radio_init();
    Serial.printf("[boot] radio_init=%d\n", (int)rok);
    if (rok) {
      fast_rng.begin(radio_driver.getRngSeed());
      SPIFFS.begin(true);
      loadHistory();
      store.begin();
      the_mesh.begin();
      loopback.enable();
      the_mesh.startInterface(loopback);
      client.begin();
      Serial.println("[boot] mesh + client started");
      mesh_running = true;
      app.setChannelActions(&g_channel_actions);
      app.setSettingsActions(&g_settings_actions);
      loadPasswords();
      app.setRepeaterActions(&g_rpt_actions);
      app.setContactActions(&g_contact_actions);
    }
    Serial1.begin(kGpsBaud, SERIAL_8N1, kGpsRx, kGpsTx);
    gpsSend(kGpsOnlyGgaRmc);  // only the sentences we parse: less UART work
    app.setGps(&g_gps_fix, &g_gps_actions);
  }

  cm::ui::renderSplash(canvas, g_display, mesh_running ? strings::splash_ready : strings::splash_no_radio);
  canvas.pushSprite(0, 0);
  constexpr uint32_t kSplashMs = 1500;
  while (millis() - splash_start < kSplashMs) delay(10);

  // Tell the user when the last run ended in a crash, not a power-off.
  const esp_reset_reason_t why = esp_reset_reason();
  Serial.printf("[boot] reset reason %d\n", (int)why);
  if (why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT)
    app.showStatus(strings::status_restarted_crash);
  else if (why == ESP_RST_BROWNOUT)
    app.showStatus(strings::status_restarted_power);

  // Power saving: Wi-Fi is never started (WiFi.h is not linked on purpose,
  // it costs ~400 KB flash) and Bluetooth is stopped. The CPU speed follows
  // the screen (setCpuFast): full speed while it is on, 80 MHz while off.
  btStop();
  setCpuFast(true);
  Serial.printf("[boot] cpu %d MHz\n", getCpuFrequencyMhz());
}

// Each NEW key press -> one input::KeyEvent -> App::handleKey. Keys are
// tracked by position (KeyTracker), so holding one key while pressing the next
// (fast typing) no longer types the held one twice, and switch bounce is ignored.
static void poll_keys() {
  static cm::input::KeyTracker tracker;
  auto& kb = M5Cardputer.Keyboard;
  uint8_t ids[cm::input::KeyTracker::kMaxKeys];
  size_t n = 0;
  for (const auto& p : kb.keyList()) {
    if (n >= cm::input::KeyTracker::kMaxKeys) break;
    ids[n++] = (uint8_t)(p.y * 16 + p.x);
  }
  uint8_t fresh[8];
  const size_t m = tracker.update(ids, n, millis(), fresh, sizeof(fresh));
  if (m == 0) return;
  auto& ks = kb.keysState();  // modifier state (Fn, Shift) for the new keys
  for (size_t i = 0; i < m; i++) {
    Point2D_t pos;
    pos.x = fresh[i] % 16;
    pos.y = fresh[i] / 16;
    const KeyValue_t kv = kb.getKeyValue(pos);
    cm::input::KeyEvent key = {};
    key.fn = ks.fn;
    key.shift = ks.shift;
    switch (kv.value_first) {
      case KEY_FN:
      case KEY_LEFT_SHIFT:
      case KEY_LEFT_CTRL:
      case KEY_LEFT_ALT:
        continue;  // a modifier on its own does nothing
      case KEY_OPT: key.opt = true; break;  // emoji picker in text fields
      case KEY_TAB: key.tab = true; break;
      case KEY_BACKSPACE: key.backspace = true; break;
      case KEY_ENTER: key.enter = true; break;
      default:
        key.ch = (char)((ks.ctrl || ks.shift || kb.capslocked()) ? kv.value_second : kv.value_first);
        break;
    }
    // The first key on a dark screen only switches it back on.
    const bool was_off = g_power.brightness() == cm::power::ScreenOff;
    g_last_key_ms = millis();
    setCpuFast(true);  // handle this key at full speed (the screen comes on next)
    if (was_off) continue;
    app.handleKey(key);  // ESC is not reported by the driver; ` is Back
  }
}

// Minimal screen for boards without the Cap LoRa-1262.
static void draw_no_cap() {
  static bool drawn = false;
  if (drawn) return;
  drawn = true;
  canvas.fillSprite(TFT_BLACK);
  canvas.setTextColor(TFT_WHITE);
  canvas.setTextDatum(textdatum_t::top_left);
  canvas.drawString(strings::no_cap_found, 8, 40);
  canvas.drawString(strings::no_cap_later_1, 8, 60);
  canvas.drawString(strings::no_cap_later_2, 8, 72);
  canvas.pushSprite(0, 0);
}

void loop() {
  M5Cardputer.update();

  if (!board.hasCap()) {
    draw_no_cap();
    return;
  }

  saveTransmitIfChanged(app.transmitOn());
  if (mesh_running) {
    saveHistoryIfDue();
    the_mesh.loop();
    rtc_clock.tick();
    client.loop();
    static int last_state = -1;
    int st = (int)client.state();
    if (st != last_state) {
      Serial.printf("[client] state %d -> %d err=%s\n", last_state, st, client.lastError() ? client.lastError() : "");
      last_state = st;
    }
    // Keep our advert position current (it changes after "Advertise this position").
    if (const cm::proto::SelfInfo* si = client.selfInfo()) {
      g_self_pos[0] = si->lat;
      g_self_pos[1] = si->lon;
      if (client.isReady()) app.setSelfInfo(si);  // keeps our name current for @mentions
    }
    migrateFavs(app.waiting());
    static bool self_seen = false;
    if (!self_seen && client.isReady()) {
      client.requestClock();  // read the engine's clock once for the status bar and times
      app.setSelfInfo(client.selfInfo());
      self_seen = true;
    }
  }

  // GPS: while it should be awake, feed its bytes to the parser. While power
  // save (or Off) wants it asleep, bytes mean a standby chunk ended: drop them
  // and send it back to standby (at most once a second).
  const bool gps_on = g_power.gpsOn();
  static bool gps_was_on = true;
  static uint32_t next_standby = 0;
  if (gps_on != gps_was_on) {
    gps_was_on = gps_on;
    if (!gps_on) {
      gpsSend(kGpsStandby);
      next_standby = millis() + 1000;
    }
  }
  if (gps_on) {
    while (Serial1.available() > 0) g_gps.feed((char)Serial1.read());
  } else {
    bool heard = false;
    while (Serial1.available() > 0) {
      Serial1.read();
      heard = true;
    }
    if (heard && (int32_t)(millis() - next_standby) >= 0) {
      gpsSend(kGpsStandby);
      next_standby = millis() + 1000;
    }
  }
  const bool gps_sleeping = !gps_on && g_power_set.gps_mode == cm::power::GpsPowerSave;
  if (gps_sleeping != app.gpsSleeping()) {
    app.setGpsSleeping(gps_sleeping);
    if (app.tab() == 3) app.refresh();
  }
  // A fix counts for the early switch-off only while sentences keep arriving.
  static uint32_t last_sentence_count = 0;
  static uint32_t last_sentence_ms = 0;
  if (g_gps.sentences() != last_sentence_count) {
    last_sentence_count = g_gps.sentences();
    last_sentence_ms = millis();
    if (g_gps.fix().unix_time != g_gps_time) {  // a new second from the GPS
      g_gps_time = g_gps.fix().unix_time;
      g_gps_time_ms = millis();
    }
  }
  const bool gps_fix_ok = gps_on && g_gps.fix().valid && g_gps.fix().unix_time > 1704067200u &&
                          (millis() - last_sentence_ms) < 3000;
  // Refresh the GPS tab every 2 s while it has new data (the tab reads
  // g_gps_fix when it rebuilds); the zone and clock checks ride along.
  static uint32_t next_gps_ui = 0;
  static uint32_t last_sentences = 0;
  if ((int32_t)(millis() - next_gps_ui) >= 0) {
    next_gps_ui = millis() + 2000;
    if (g_gps.sentences() != last_sentences) {
      last_sentences = g_gps.sentences();
      g_gps_fix = g_gps.fix();
      // Auto zone: remember the zone found from the position; save and refresh
      // the Setup tab when it changed.
      if (g_gps_fix.valid &&
          cm::tz::setAutoZone(g_time, cm::tz::zoneFor(g_gps_fix.lat_e6, g_gps_fix.lon_e6))) {
        saveTime();
        if (app.tab() == 4) app.refresh();
      }
      if (app.tab() == 3) app.refresh();
    }
    // Auto clock from GPS: when the device clock is unknown or off by more
    // than 2 s, set it from the GPS time; retried at most every 10 minutes.
    const uint32_t gps_now = gpsTimeNow();
    if (g_time.source == cm::tz::ClockGps && mesh_running && client.isReady() && !app.waiting() &&
        gps_now != 0) {
      uint32_t dev = client.nowUnix();
      uint32_t diff = dev > gps_now ? dev - gps_now : gps_now - dev;
      static uint32_t last_try = 0;
      static bool tried = false;
      if ((dev == 0 || diff > 2) && (!tried || (int32_t)(millis() - last_try) >= 600000)) {
        client.setClock(gps_now);
        last_try = millis();
        tried = true;
      }
    }
  }

  // First boot: run the setup wizard once the radio has told us its name
  // (or after 5 s / without a radio, so it never blocks).
  static bool wizard_started = false;
  if (!g_setup_done && !wizard_started &&
      (!mesh_running || client.isReady() || millis() > 5000)) {
    if (mesh_running && client.selfInfo()) app.setSelfInfo(client.selfInfo());
    app.startWizard();
    wizard_started = true;
  }

  checkPendingPassword();
  if (mesh_running) petWatchMesh();
  savePetIfDue();
  app.tick(millis());
  poll_keys();

  // Sounds: a new incoming message beeps once (a rising triple when it
  // @mentions us); otherwise the App may ask for a tone.
  static uint32_t last_incoming = 0;
  bool incoming_tune = false;
  if (g_store.incoming_counter != last_incoming) {
    last_incoming = g_store.incoming_counter;
    app.refresh();  // lets the App look at the new messages for mentions
    incoming_tune = true;
  }
  const bool new_message = incoming_tune;  // before a mention tune clears it
  switch (app.takeSound()) {
    case cm::ui::Sound::Select: playTune(kTuneSelect, 1); break;
    case cm::ui::Sound::Send: playTune(kTuneSend, 2); break;
    case cm::ui::Sound::Fail: playTune(kTuneFail, 1); break;
    case cm::ui::Sound::Mention:
      playTune(kTuneMention, 3);
      incoming_tune = false;
      break;
    case cm::ui::Sound::None: break;
  }
  if (incoming_tune) playTune(kTuneReceive, 2);
  pumpSound();

  // Battery saving: full for 30 s after a key, then dim, then off (Setup).
  // The GPS tab or radar keeps the GPS awake while it is on screen.
  uint32_t now = millis();
  const bool gps_screen = app.tab() == 3 && !app.inFox() && !app.foxIdle() &&
                          g_power.brightness() != cm::power::ScreenOff;
  g_power.tick(now, g_last_key_ms, gps_screen, gps_fix_ok, new_message);
  const uint8_t level = g_power.brightness();
  static uint8_t applied_level = 255;
  static bool force_draw = false;
  if (level != applied_level) {
    if (applied_level == cm::power::ScreenOff) force_draw = true;  // the canvas is stale
    applied_level = level;
    setCpuFast(level != cm::power::ScreenOff);
    g_charge.loadChanged();  // not a plug or unplug
    uint8_t dim = g_full_bright / 4;
    if (dim < 8) dim = 8;
    M5Cardputer.Display.setBrightness(level == cm::power::ScreenFull ? g_full_bright
                                      : level == cm::power::ScreenDim ? dim
                                                                      : 0);
  }

  // Redraw when the UI or the store changed, or every 500 ms for the cursor
  // blink; at most every 50 ms. Nothing is drawn while the screen is off.
  static uint32_t last_draw = 0;
  static uint32_t next_blink = 0;
  static uint32_t last_counter = 0;
  if (g_store.change_counter != last_counter) {  // new contacts/channels/messages
    last_counter = g_store.change_counter;
    app.refresh();
  }
  // While a channel change is pending, poll it: a failed op does not touch the
  // store, so Done/Failed must come from op_result(), not the change counter.
  static uint32_t next_op_poll = 0;
  if (mesh_running && app.waiting() && (int32_t)(now - next_op_poll) >= 0) {
    next_op_poll = now + 250;
    app.refresh();
  }
  // Plugged in or not, from the battery voltage (once a second, even with the
  // screen off so plugging in is noticed right away).
  static uint32_t next_batt = 0;
  if ((int32_t)(now - next_batt) >= 0) {
    next_batt = now + cm::ChargeDetector::kSampleMs;
    const int mv = board.getBattMilliVolts();
    const bool changed = g_charge.feed(mv, now);
    app.setBattery(mv, g_charge.recentStep(), (uint8_t)g_charge.state());
    if (app.tab() == 4 && app.mode() == cm::ui::Mode::Normal) app.refresh();  // live Setup line
    if (changed) {
      force_draw = true;
      Serial.printf("[batt] %d mV: %s\n", mv,
                    g_charge.state() == cm::ChargeDetector::Charging       ? "charging"
                    : g_charge.state() == cm::ChargeDetector::UsbNoBattery ? "USB, battery off"
                                                                           : "on battery");
    }
    static uint32_t next_log = 0;
    if ((int32_t)(now - next_log) >= 0) {  // voltage in the log, to tune the thresholds
      next_log = now + 30000;
      Serial.printf("[batt] %d mV\n", mv);
    }
  }
  if (level == cm::power::ScreenOff) {
    // Nothing to draw. With no pending op, yield 5 ms so the idle task can
    // run; the mesh loop above still runs every iteration, so radio packets
    // (interrupt-flag driven) are not missed.
    if (!app.waiting()) delay(5);
    return;
  }
  bool need = app.dirty() || force_draw;
  force_draw = false;
  const bool charging_anim = g_charge.state() == cm::ChargeDetector::Charging;
  if ((int32_t)(now - next_blink) >= 0 &&
      (level == cm::power::ScreenFull || app.animating() || charging_anim)) {
    need = true;
    // the fox moves at 4 frames/s; the charging battery fills in 400 ms steps
    next_blink = now + (app.animating() ? 250 : charging_anim ? 400 : 500);
  }
  if (need && (int32_t)(now - last_draw) >= 50) {
    last_draw = now;
    cm::ui::StatusInfo s;
    static cm::BattFilter batt;  // one-minute average: no 57/58 % flicker
    s.batt_pct = batt.feed(board.battPercent(), now);
    s.radio_ok = radio_ok;
    s.client_ready = client.isReady();
    s.unread_total = g_store.totalUnread();
    uint32_t nu = client.nowUnix();
    s.now_unix = nu > 1704067200u ? nu : 0;  // 0 = clock not set yet (no times shown)
    s.utc_offset_s = cm::tz::localOffsetSec(g_time, s.now_unix);
    s.hour24 = g_time.hour24;
    s.now_ms = now;
    s.charge = (uint8_t)g_charge.state();
    cm::ui::renderApp(canvas, app, s, g_display);
    canvas.pushSprite(0, 0);
    app.clearDirty();
  }
}