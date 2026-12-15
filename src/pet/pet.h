#pragma once
// MeshFox companion: a small game character, like the Flipper Zero's dolphin.
// No AI: a few counters and rules. It earns XP when the mesh is used (messages,
// new contacts, adverts, repeater logins), gets bored and sad when left alone,
// and can be patted and (optionally) fed. Pure C++17, tested natively.
// Times are unix seconds; 0 means "clock not set yet" and pauses the decay.

#include <stddef.h>
#include <stdint.h>

namespace cm {
namespace pet {

enum class Mood : uint8_t { Happy, Content, Bored, Sad, Hungry, Sleepy, Excited };

enum class Event : uint8_t {
  MsgSent,        // we sent a message
  MsgReceived,    // a message arrived
  ContactAdded,   // a new node joined the contact list
  AdvertSent,     // we sent an advert
  RepeaterLogin,  // logged in to a repeater
  Pat,            // Enter on the fox screen
  Feed,           // f on the fox screen (only while food is on)
};

constexpr int kMaxLevel = 10;

// Saved as-is (serialize/deserialize); new fields go at the end.
struct Stats {
  uint32_t xp;
  uint8_t fun;      // 0..100
  uint8_t food;     // 0..100 (ignored while food is off)
  uint32_t last;    // unix time the needs were last brought up to date (0 = never)
  uint32_t born;    // unix time it was first seen with a set clock (0 = unknown)
  uint32_t msgs_sent, msgs_recv, nodes_met, pats, feeds;
  uint32_t day;     // unix day of pats_today
  uint16_t pats_today;
  uint32_t hour;    // unix hour of recv_xp_hour
  uint16_t recv_xp_hour;
};

class Pet {
 public:
  // Decay: fun loses 1 point per kFunDecayS, food 1 per kFoodDecayS. A long
  // gap (device off) counts at most kMaxGapS, so it is sad but never gone.
  static constexpr uint32_t kFunDecayS = 30 * 60;
  static constexpr uint32_t kFoodDecayS = 20 * 60;
  static constexpr uint32_t kMaxGapS = 3 * 24 * 3600;
  static constexpr uint32_t kExciteS = 12;  // excited look after news
  static constexpr uint16_t kPatXpPerDay = 20;
  static constexpr uint16_t kRecvXpPerHour = 20;

  Pet();

  bool food_enabled = true;

  // Brings the needs up to date. Call about once a minute (and after loading).
  void tick(uint32_t now);
  // Returns false when it did nothing (e.g. Feed while full or food off).
  bool event(Event e, uint32_t now);

  Mood mood(uint32_t now, int local_hour) const;
  int level() const;
  uint32_t xpLevelStart() const;  // XP where the current level began
  uint32_t xpLevelNext() const;   // XP for the next level (== start at max level)
  uint32_t daysTogether(uint32_t now) const;
  const Stats& stats() const { return s_; }

  // 4-byte magic + version + Stats. Returns bytes written, 0 if cap is too small.
  size_t serialize(uint8_t* out, size_t cap) const;
  bool deserialize(const uint8_t* in, size_t len);  // false: keeps the fresh state
  static constexpr size_t kBlobSize = 5 + sizeof(Stats);

  // True after a change worth saving; clear it once saved.
  bool dirty = false;

 private:
  void addXp(uint32_t n) { s_.xp += n; dirty = true; }
  void addFun(int n);
  Stats s_;
  uint32_t excite_until_ = 0;
  uint32_t fun_rem_ = 0, food_rem_ = 0;  // seconds carried over between ticks
};

const char* moodName(Mood m);

}  // namespace pet
}  // namespace cm
