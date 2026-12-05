// What a decoded keyboard key types in the Typing scene, pure.

#include <gtest/gtest.h>

#include "BlePageTurner.h"

namespace bleturner {
namespace {

bool none(const TypedKey k) { return k.ch == 0 && k.special == TypedSpecial::None; }

TEST(TypedKeyTest, PrintableTypes) {
  EXPECT_EQ(typedKeyFor('a', TypedSpecial::None, 0).ch, 'a');
  EXPECT_EQ(typedKeyFor('A', TypedSpecial::None, 0x02).ch, 'A') << "left Shift types";
  EXPECT_EQ(typedKeyFor('A', TypedSpecial::None, 0x20).ch, 'A') << "right Shift types";
  EXPECT_EQ(typedKeyFor(' ', TypedSpecial::None, 0).ch, ' ');
  EXPECT_EQ(typedKeyFor('~', TypedSpecial::None, 0).ch, '~');
}

TEST(TypedKeyTest, ShortcutsTypeNothing) {
  for (const uint8_t mods : {0x01, 0x04, 0x08, 0x10, 0x40, 0x80, 0x03}) {
    EXPECT_TRUE(none(typedKeyFor('c', TypedSpecial::None, mods))) << "mods 0x" << std::hex << int(mods);
  }
  EXPECT_TRUE(none(typedKeyFor(0, TypedSpecial::Enter, 0x01)));
}

TEST(TypedKeyTest, SpecialsPassThrough) {
  for (const TypedSpecial s :
       {TypedSpecial::Backspace, TypedSpecial::Escape, TypedSpecial::Tab, TypedSpecial::Right, TypedSpecial::Enter}) {
    const TypedKey k = typedKeyFor(0, s, 0);
    EXPECT_EQ(k.special, s);
    EXPECT_EQ(k.ch, 0);
  }
  EXPECT_EQ(typedKeyFor(0, TypedSpecial::Enter, 0x02).special, TypedSpecial::Enter) << "Shift+Enter is Enter";
}

TEST(TypedKeyTest, ConsumerAndControlTypeNothing) {
  EXPECT_TRUE(none(typedKeyFor(0, TypedSpecial::None, 0))) << "a volume key: no character, no special";
  EXPECT_TRUE(none(typedKeyFor('\x7f', TypedSpecial::None, 0)));
  EXPECT_TRUE(none(typedKeyFor('\x1b', TypedSpecial::None, 0)));
}

}  // namespace
}  // namespace bleturner
