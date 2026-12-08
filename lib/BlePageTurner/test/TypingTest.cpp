// The Typing scene: a screen that takes a keyboard (LEARN) starts the radio under the heap rules,
// reconnects whichever bonded device comes up, and hands decoded keys to Host::type.

#include <gtest/gtest.h>

#include <cstring>

#include "Fakes.h"
#include "Runtime.h"

namespace {

using bleturner::Config;
using bleturner::Scene;
using bleturner::TypedSpecial;
using bleturner::Where;
using fake::host;
using fake::radio;

class TypingTest : public ::testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    config.enabled = 1;
    std::strcpy(config.peerAddr, "7d:de:5c:bd:ae:ca");
    bleturner::begin(fake::hostFns(), config);
    radio().queueStarts = true;
  }
  static Scene typing(const uint32_t visit = 1, const bool shown = true) {
    Scene s{};
    s.where = Where::Typing;
    s.visit = visit;
    s.pageShown = shown;
    return s;
  }
  bool pass(const Scene& s) {
    const bool acted = bleturner::tick(s);
    if (radio().startQueued) radio().runStart();
    return acted;
  }
  // A radio up and serving the screen: the pass after the start arms reconnect, clears what was
  // queued before the screen was up and starts the idle clock.
  void running() {
    pass(typing());
    ASSERT_TRUE(radio().running);
    pass(typing());
  }
  static void key(const char ch, const TypedSpecial special = TypedSpecial::None, const uint8_t mods = 0,
                  const bool pressed = true) {
    bleturner::port::KeyPress k;
    k.ch = ch;
    k.special = special;
    k.mods = mods;
    k.pressed = pressed;
    radio().keys.push_back(k);
  }
  bool armedAny() const {
    for (const auto& e : radio().events) {
      if (e == "arm-any") return true;
    }
    return false;
  }
  Config config;
};

TEST_F(TypingTest, StartsOncePerVisitAfterThePaint) {
  pass(typing(1, false));
  EXPECT_EQ(radio().creates, 0u) << "the screen paints its own frame first";
  pass(typing());
  EXPECT_EQ(radio().creates, 1u);
  EXPECT_TRUE(radio().running);
  for (int i = 0; i < 5; ++i) pass(typing());
  EXPECT_EQ(radio().creates, 1u);
}

TEST_F(TypingTest, ArmsAnyBondNotTheChosenOne) {
  running();
  EXPECT_TRUE(armedAny());
  EXPECT_TRUE(radio().armedAddr.empty()) << "the chosen remote may be a page turner";
  pass(typing());
  unsigned arms = 0;
  for (const auto& e : radio().events) arms += e == "arm-any";
  EXPECT_EQ(arms, 1u) << "once per visit";
}

TEST_F(TypingTest, DeliversTypedKeysAndCountsThemAsActivity) {
  running();
  key('h');
  key('i');
  key(0, TypedSpecial::Backspace);
  key('c', TypedSpecial::None, 0x01);
  key('x', TypedSpecial::None, 0, false);
  EXPECT_TRUE(pass(typing()));
  ASSERT_EQ(host().typed.size(), 3u);
  EXPECT_EQ(host().typed[0].ch, 'h');
  EXPECT_EQ(host().typed[1].ch, 'i');
  EXPECT_EQ(host().typed[2].special, TypedSpecial::Backspace);
  EXPECT_TRUE(host().delivered.empty()) << "no page actions in the Typing scene";
  EXPECT_TRUE(radio().keys.empty());
}

TEST_F(TypingTest, KeysQueuedBeforeTheScreenWasUpAreDropped) {
  running();
  key('z');
  pass(typing(2, false));
  pass(typing(2));
  EXPECT_TRUE(host().typed.empty()) << "a key typed while the screen changed belongs to neither";
  key('y');
  pass(typing(2));
  ASSERT_EQ(host().typed.size(), 1u);
  EXPECT_EQ(host().typed[0].ch, 'y');
}

// A known remote's raw button codes decode as letters (0x04 is 'a'): a device with a button table,
// learned or built in, is a page turner and never types.
TEST_F(TypingTest, ARemoteWithAButtonTableNeverTypes) {
  running();
  radio().connected = true;
  radio().addr = "11:22:33:44:55:66";
  radio().name = "Free3-R";
  key('a');
  key(0, TypedSpecial::Enter);
  EXPECT_FALSE(pass(typing()));
  EXPECT_TRUE(host().typed.empty());
  radio().name = "Some Keyboard";
  key('a');
  EXPECT_TRUE(pass(typing()));
  ASSERT_EQ(host().typed.size(), 1u);
}

TEST_F(TypingTest, NothingTakenIsNotActivity) {
  running();
  host().typeResult = false;
  key('a');
  EXPECT_FALSE(pass(typing()));
  EXPECT_EQ(host().typed.size(), 1u);
}

TEST_F(TypingTest, RawEdgesAreDrained) {
  running();
  bleturner::port::RawEdge e;
  e.value = 0x04;
  e.pressed = true;
  radio().raw.push_back(e);
  e.pressed = false;
  radio().raw.push_back(e);
  pass(typing());
  EXPECT_TRUE(radio().raw.empty());
  EXPECT_TRUE(host().delivered.empty());
}

TEST_F(TypingTest, WifiStopsIt) {
  running();
  Scene s = typing();
  s.wifiOn = true;
  pass(s);
  EXPECT_FALSE(radio().running);
  pass(s);
  EXPECT_EQ(radio().creates, 1u) << "and keeps it off while Wi-Fi is on";
}

TEST_F(TypingTest, ATapWakesAnIdleRadio) {
  running();
  radio().now += bleturner::kIdleOffMs;
  pass(typing());
  ASSERT_FALSE(radio().running);
  ASSERT_TRUE(bleturner::status().idleStopped);
  for (int i = 0; i < 5; ++i) pass(typing());
  EXPECT_EQ(radio().creates, 1u) << "idle passes never restart it";
  Scene s = typing();
  s.localKey = true;
  pass(s);
  EXPECT_EQ(radio().creates, 2u);
  EXPECT_TRUE(radio().running);
}

// Home's radio idles out while the page turner is off; opening LEARN must not inherit that.
TEST_F(TypingTest, ANewVisitStartsAgainAfterAnIdleStop) {
  running();
  radio().now += bleturner::kIdleOffMs;
  pass(typing());
  ASSERT_FALSE(radio().running);
  pass(typing());
  EXPECT_EQ(radio().creates, 1u);
  pass(typing(2));
  EXPECT_EQ(radio().creates, 2u);
  EXPECT_TRUE(radio().running);
}

TEST_F(TypingTest, ARefusalNeverRestarts) {
  host().heap = {81920, 16384};
  for (uint32_t visit = 1; visit <= 6; ++visit) {
    pass(typing(visit));
    radio().now += 6000;
    pass(typing(visit));
  }
  EXPECT_EQ(radio().beginCalls, 0u);
  EXPECT_EQ(host().restarts, 0u);
  EXPECT_FALSE(bleturner::detail::heapRestartWanted());
}

TEST_F(TypingTest, SleepStopsIt) {
  running();
  EXPECT_TRUE(bleturner::beforeSleep(2000));
  EXPECT_FALSE(radio().running);
}

TEST_F(TypingTest, LeavingStopsIt) {
  running();
  EXPECT_TRUE(bleturner::beforeScreenChange(0, false));
  EXPECT_FALSE(radio().running);
}

}  // namespace
