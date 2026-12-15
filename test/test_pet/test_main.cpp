// Unity tests for src/pet (the MeshFox companion's rules).
#include <unity.h>
#include <stdio.h>
#include "pet/pet.h"

using namespace cm::pet;

void setUp(void) {}
void tearDown(void) {}

static const uint32_t T0 = 1797300000u;  // some daytime moment
static const int NOON = 12;

void test_new_fox_and_clock_unknown(void) {
  Pet p;
  TEST_ASSERT_EQUAL_INT(1, p.level());
  p.tick(0);  // no clock: nothing happens
  TEST_ASSERT_EQUAL_UINT32(0, p.stats().born);
  p.tick(T0);
  TEST_ASSERT_EQUAL_UINT32(T0, p.stats().born);
  TEST_ASSERT_EQUAL_UINT32(1, p.daysTogether(T0));
  TEST_ASSERT_EQUAL_UINT32(3, p.daysTogether(T0 + 2 * 86400 + 5));
}

void test_decay_and_long_gap_cap(void) {
  Pet p;
  p.tick(T0);
  p.tick(T0 + 30 * 60 * 10);  // 5 h: fun -10, food -15
  TEST_ASSERT_EQUAL_UINT8(60, p.stats().fun);
  TEST_ASSERT_EQUAL_UINT8(65, p.stats().food);
  // Many small ticks lose the same as one big one (remainders carry over).
  Pet q;
  q.tick(T0);
  for (uint32_t t = 61; t <= 5u * 3600; t += 61) q.tick(T0 + t);
  q.tick(T0 + 5 * 3600);
  TEST_ASSERT_UINT8_WITHIN(1, 60, q.stats().fun);
  // A month away counts as 3 days: empty, but nothing breaks.
  p.tick(T0 + 30u * 86400);
  TEST_ASSERT_EQUAL_UINT8(0, p.stats().fun);
  TEST_ASSERT_EQUAL_UINT8(0, p.stats().food);
  TEST_ASSERT_EQUAL(Mood::Hungry, p.mood(T0 + 30u * 86400, NOON));
  p.food_enabled = false;
  TEST_ASSERT_EQUAL(Mood::Sad, p.mood(T0 + 30u * 86400, NOON));
}

void test_food_off_keeps_food_still(void) {
  Pet p;
  p.food_enabled = false;
  p.tick(T0);
  p.tick(T0 + 10 * 3600);
  TEST_ASSERT_EQUAL_UINT8(80, p.stats().food);
  TEST_ASSERT_FALSE(p.event(Event::Feed, T0));
}

void test_events_xp_caps_and_levels(void) {
  Pet p;
  p.tick(T0);
  for (int i = 0; i < 30; i++) p.event(Event::Pat, T0 + i);
  TEST_ASSERT_EQUAL_UINT32(20, p.stats().xp);  // 20 pat XP a day
  TEST_ASSERT_EQUAL_UINT32(30, p.stats().pats);
  p.event(Event::Pat, T0 + 86400);  // next day counts again
  TEST_ASSERT_EQUAL_UINT32(21, p.stats().xp);
  for (int i = 0; i < 40; i++) p.event(Event::MsgReceived, T0 + 86400 + i);
  TEST_ASSERT_EQUAL_UINT32(41, p.stats().xp);  // 20 receive XP an hour
  p.event(Event::MsgSent, T0);
  p.event(Event::ContactAdded, T0);
  p.event(Event::AdvertSent, T0);
  p.event(Event::RepeaterLogin, T0);
  TEST_ASSERT_EQUAL_UINT32(41 + 3 + 5 + 2 + 5, p.stats().xp);
  TEST_ASSERT_EQUAL_INT(2, p.level());  // 50 XP
  TEST_ASSERT_EQUAL_UINT32(50, p.xpLevelStart());
  TEST_ASSERT_EQUAL_UINT32(150, p.xpLevelNext());
  for (int i = 0; i < 2000; i++) p.event(Event::RepeaterLogin, T0);
  TEST_ASSERT_EQUAL_INT(kMaxLevel, p.level());
  TEST_ASSERT_EQUAL_UINT32(p.xpLevelStart(), p.xpLevelNext());
}

void test_mood_rules(void) {
  Pet p;
  p.tick(T0);
  TEST_ASSERT_EQUAL(Mood::Happy, p.mood(T0, NOON));     // (70 + 80) / 2 = 75
  TEST_ASSERT_EQUAL(Mood::Sleepy, p.mood(T0, 23));
  TEST_ASSERT_EQUAL(Mood::Sleepy, p.mood(T0, 3));
  p.event(Event::MsgReceived, T0);
  TEST_ASSERT_EQUAL(Mood::Excited, p.mood(T0 + 5, 3));  // news wakes it
  TEST_ASSERT_EQUAL(Mood::Sleepy, p.mood(T0 + 20, 3));
  p.tick(T0 + 18 * 3600);  // fun 72 - 36 = 36 -> bored; food 80 - 54 = 26
  TEST_ASSERT_EQUAL(Mood::Bored, p.mood(T0 + 18 * 3600, NOON));
  p.tick(T0 + 19 * 3600);  // food 23 -> hungry beats bored
  TEST_ASSERT_EQUAL(Mood::Hungry, p.mood(T0 + 19 * 3600, NOON));
  TEST_ASSERT_TRUE(p.event(Event::Feed, T0 + 19 * 3600));
  TEST_ASSERT_EQUAL_UINT8(58, p.stats().food);
  TEST_ASSERT_TRUE(p.event(Event::Feed, T0 + 19 * 3600));   // 93
  TEST_ASSERT_FALSE(p.event(Event::Feed, T0 + 19 * 3600));  // full
}

void test_save_load(void) {
  Pet p;
  p.tick(T0);
  p.event(Event::MsgSent, T0);
  uint8_t buf[Pet::kBlobSize];
  TEST_ASSERT_EQUAL_UINT(Pet::kBlobSize, p.serialize(buf, sizeof(buf)));
  Pet q;
  TEST_ASSERT_TRUE(q.deserialize(buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_UINT32(3, q.stats().xp);
  TEST_ASSERT_EQUAL_UINT32(1, q.stats().msgs_sent);
  buf[0] = 'X';
  Pet r;
  TEST_ASSERT_FALSE(r.deserialize(buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_UINT32(0, r.stats().xp);
  TEST_ASSERT_FALSE(r.deserialize(buf, 3));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_new_fox_and_clock_unknown);
  RUN_TEST(test_decay_and_long_gap_cap);
  RUN_TEST(test_food_off_keeps_food_still);
  RUN_TEST(test_events_xp_caps_and_levels);
  RUN_TEST(test_mood_rules);
  RUN_TEST(test_save_load);
  return UNITY_END();
}
