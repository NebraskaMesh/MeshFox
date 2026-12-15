#include "pet/pet.h"

#include <string.h>

namespace cm {
namespace pet {

namespace {
const uint32_t kLevelXp[kMaxLevel] = {0, 50, 150, 350, 700, 1200, 2000, 3000, 4500, 6500};
constexpr uint8_t kVersion = 1;
}  // namespace

Pet::Pet() {
  memset(&s_, 0, sizeof(s_));
  s_.fun = 70;
  s_.food = 80;
}

void Pet::addFun(int n) {
  int f = (int)s_.fun + n;
  if (f < 0) f = 0;
  if (f > 100) f = 100;
  if (f != s_.fun) dirty = true;
  s_.fun = (uint8_t)f;
}

void Pet::tick(uint32_t now) {
  if (now == 0) return;  // clock not set: nothing moves
  if (s_.born == 0) {
    s_.born = now;
    dirty = true;
  }
  if (s_.last == 0 || now < s_.last) {  // first tick, or the clock went back
    s_.last = now;
    dirty = true;
    return;
  }
  uint32_t gap = now - s_.last;
  if (gap < 60) return;
  s_.last = now;
  if (gap > kMaxGapS) gap = kMaxGapS;
  fun_rem_ += gap;
  const uint32_t fun_loss = fun_rem_ / kFunDecayS;
  fun_rem_ %= kFunDecayS;
  addFun(-(int)(fun_loss > 100 ? 100 : fun_loss));
  if (food_enabled) {
    food_rem_ += gap;
    uint32_t food_loss = food_rem_ / kFoodDecayS;
    food_rem_ %= kFoodDecayS;
    if (food_loss > s_.food) food_loss = s_.food;
    if (food_loss) {
      s_.food = (uint8_t)(s_.food - food_loss);
      dirty = true;
    }
  }
}

bool Pet::event(Event e, uint32_t now) {
  const uint32_t day = now / 86400, hour = now / 3600;
  switch (e) {
    case Event::MsgSent:
      s_.msgs_sent++;
      addXp(3);
      addFun(5);
      break;
    case Event::MsgReceived:
      s_.msgs_recv++;
      if (s_.hour != hour) {
        s_.hour = hour;
        s_.recv_xp_hour = 0;
      }
      if (s_.recv_xp_hour < kRecvXpPerHour) {
        s_.recv_xp_hour++;
        addXp(1);
      }
      addFun(2);
      excite_until_ = now + kExciteS;
      break;
    case Event::ContactAdded:
      s_.nodes_met++;
      addXp(5);
      addFun(5);
      excite_until_ = now + kExciteS;
      break;
    case Event::AdvertSent:
      addXp(2);
      addFun(2);
      break;
    case Event::RepeaterLogin:
      addXp(5);
      addFun(3);
      break;
    case Event::Pat:
      s_.pats++;
      if (s_.day != day) {
        s_.day = day;
        s_.pats_today = 0;
      }
      if (s_.pats_today < kPatXpPerDay) {
        s_.pats_today++;
        addXp(1);
      }
      addFun(3);
      break;
    case Event::Feed:
      if (!food_enabled || s_.food >= 90) return false;
      s_.feeds++;
      s_.food = (uint8_t)(s_.food + 35 > 100 ? 100 : s_.food + 35);
      addFun(2);
      break;
  }
  dirty = true;
  return true;
}

Mood Pet::mood(uint32_t now, int local_hour) const {
  if (now != 0 && now < excite_until_) return Mood::Excited;
  if (local_hour >= 23 || (local_hour >= 0 && local_hour < 6)) return Mood::Sleepy;
  if (food_enabled && s_.food < 25) return Mood::Hungry;
  if (s_.fun < 15) return Mood::Sad;
  if (s_.fun < 40) return Mood::Bored;
  const int avg = food_enabled ? (s_.fun + s_.food) / 2 : s_.fun;
  return avg >= 70 ? Mood::Happy : Mood::Content;
}

int Pet::level() const {
  int l = 1;
  while (l < kMaxLevel && s_.xp >= kLevelXp[l]) l++;
  return l;
}

uint32_t Pet::xpLevelStart() const { return kLevelXp[level() - 1]; }

uint32_t Pet::xpLevelNext() const {
  const int l = level();
  return l >= kMaxLevel ? kLevelXp[kMaxLevel - 1] : kLevelXp[l];
}

uint32_t Pet::daysTogether(uint32_t now) const {
  if (s_.born == 0 || now < s_.born) return 0;
  return (now - s_.born) / 86400 + 1;
}

size_t Pet::serialize(uint8_t* out, size_t cap) const {
  if (cap < kBlobSize) return 0;
  memcpy(out, "MFPT", 4);
  out[4] = kVersion;
  memcpy(out + 5, &s_, sizeof(s_));
  return kBlobSize;
}

bool Pet::deserialize(const uint8_t* in, size_t len) {
  if (len != kBlobSize || memcmp(in, "MFPT", 4) != 0 || in[4] != kVersion) return false;
  Stats s;
  memcpy(&s, in + 5, sizeof(s));
  if (s.fun > 100 || s.food > 100) return false;
  s_ = s;
  return true;
}

const char* moodName(Mood m) {
  switch (m) {
    case Mood::Happy: return "Happy";
    case Mood::Content: return "Content";
    case Mood::Bored: return "Bored";
    case Mood::Sad: return "Sad";
    case Mood::Hungry: return "Hungry";
    case Mood::Sleepy: return "Sleepy";
    case Mood::Excited: return "Excited";
  }
  return "";
}

}  // namespace pet
}  // namespace cm
