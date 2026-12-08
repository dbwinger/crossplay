// Host tests for src/apps_local/ui/HwKeyboard: text-field editing from a hardware
// keyboard and the "is a keyboard typing" tracking every app shares.

#include <cstdio>
#include <string>

#include "../../src/apps_local/ui/HwKeyboard.h"
#include "../../src/apps_local/ui/HwKeyboardLink.h"

using namespace hwkb;

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool condition, const char* what, const int line) {
  ++checksRun;
  if (!condition) {
    ++checksFailed;
    std::printf("FAIL test_hwkeyboard.cpp:%d  %s\n", line, what);
  }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

Press ch(const char c) { return Press{Key::Char, c}; }
Press key(const Key k) { return Press{k, 0}; }

void testEditTextTypes() {
  std::string text = "ab";
  CHECK(editText(ch('c'), text, 8) == Edit::Edited);
  CHECK(text == "abc");
  CHECK(editText(ch(' '), text, 8) == Edit::Edited);
  CHECK(text == "abc ");
}

void testEditTextRefusesPastTheLimit() {
  std::string text = "abcd";
  CHECK(editText(ch('e'), text, 4) == Edit::Refused);
  CHECK(text == "abcd");
}

void testBackspaceErasesOneCharacter() {
  std::string text = "caf\xC3\xA9";  // café: é is two bytes
  CHECK(editText(key(Key::Backspace), text, 16) == Edit::Edited);
  CHECK(text == "caf");
  std::string empty;
  CHECK(editText(key(Key::Backspace), empty, 16) == Edit::None);
  CHECK(empty.empty());
}

void testControlKeys() {
  std::string text = "x";
  CHECK(editText(key(Key::Enter), text, 8) == Edit::Submit);
  CHECK(editText(key(Key::Tab), text, 8) == Edit::NextField);
  CHECK(editText(key(Key::Escape), text, 8) == Edit::Cancel);
  CHECK(editText(key(Key::Left), text, 8) == Edit::None);
  CHECK(editText(key(Key::Other), text, 8) == Edit::None);
  CHECK(text == "x");
}

void testPresence() {
  Presence p;
  CHECK(!p.active());
  p.saw(key(Key::Enter));
  CHECK(!p.active());  // a page turner's Enter is not typing
  p.saw(ch(' '));
  CHECK(!p.active());  // nor its Space
  p.saw(ch('a'));
  CHECK(p.active());
  CHECK(!p.update(true));
  CHECK(p.active());
  CHECK(p.update(false));
  CHECK(!p.active());
  CHECK(!p.update(false));
}

void testPressFor() {
  using bleturner::TypedKey;
  using bleturner::TypedSpecial;
  const Press a = pressFor(TypedKey{'a', TypedSpecial::None});
  CHECK(a.key == Key::Char && a.ch == 'a');
  CHECK(pressFor(TypedKey{0, TypedSpecial::Enter}).key == Key::Enter);
  CHECK(pressFor(TypedKey{0, TypedSpecial::Backspace}).key == Key::Backspace);
  CHECK(pressFor(TypedKey{0, TypedSpecial::Tab}).key == Key::Tab);
  CHECK(pressFor(TypedKey{0, TypedSpecial::Escape}).key == Key::Escape);
  CHECK(pressFor(TypedKey{0, TypedSpecial::Left}).key == Key::Left);
  CHECK(pressFor(TypedKey{0, TypedSpecial::Down}).key == Key::Down);
  CHECK(pressFor(TypedKey{0, TypedSpecial::PageDown}).key == Key::Other);
  CHECK(pressFor(TypedKey{0, TypedSpecial::Delete}).key == Key::Other);
  CHECK(pressFor(TypedKey{0, TypedSpecial::None}).key == Key::Other);
  CHECK(pressFor(TypedKey{0, TypedSpecial::Delete}).ch == 0);
}

}  // namespace

int main() {
  testPressFor();
  testEditTextTypes();
  testEditTextRefusesPastTheLimit();
  testBackspaceErasesOneCharacter();
  testControlKeys();
  testPresence();
  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
