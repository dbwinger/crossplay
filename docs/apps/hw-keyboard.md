# Bluetooth keyboards in apps

Any screen can take a BLE keyboard. LEARN was the first; Notes is the obvious
next one. Three layers, and an app touches only the last two.

| Layer | Where | What it does |
|---|---|---|
| The radio | `lib/BlePageTurner` (`Where::Typing`) | starts the radio for a screen that takes typing, reconnects any paired device, decodes keys, hands them to the host |
| The hooks | `Activity::acceptsTyping`, `Activity::onTypedKey` | routes each key to the screen in front (`ActivityManager::typeKey`) |
| The keys | `src/apps_local/ui/HwKeyboard.h`, `HwKeyboardLink.h` | a plain key type, "is a keyboard typing" tracking, text-field editing |

## What the radio does for a screen that takes typing

While the screen is in front with its own frame painted, `main.cpp` reports the
scene as `Where::Typing` and the module:

- starts the radio under the same heap checks as the reader (`RadioPolicy.h`).
  A refused start is `HeapLow`, never a heap "in pieces": there is no book to
  restart into, so it never restarts the device;
- arms reconnect to whichever bonded device advertises first, not only the
  remote chosen in settings (that one may be a page turner);
- ignores every key from a device with a button table (mapped buttons, or a
  known remote's built-in profile): those are page turners, and their raw
  button codes decode as letters;
- drops keys queued before the screen was up, then hands each key press to
  `Host::type` as a `TypedKey`: a printable ASCII character with Shift applied,
  or a special key. Keys held with Ctrl, Alt or GUI type nothing, and neither
  do releases or consumer keys such as volume;
- stops the radio when the screen goes, before sleep, and when Wi-Fi or file
  transfer is on; after 30 s with nothing connected it stops too, and a tap on
  the device brings it back (in a book a tap never does).

Coming from Home on the Sticky, a radio already up is kept, so the keyboard
stays linked into the app.

## Adding it to an app

```cpp
#include "../ui/HwKeyboardLink.h"

class NotesActivity final : public Activity {
  bool acceptsTyping() const override { return true; }
  bool onTypedKey(const bleturner::TypedKey& key) override;
  hwkb::Presence keyboard;  // a keyboard is typing on the current link
};

bool NotesActivity::onTypedKey(const bleturner::TypedKey& key) {
  const hwkb::Press press = hwkb::pressFor(key);
  RenderLock lock;  // onTypedKey runs on the main loop with no lock held
  keyboard.saw(press);
  switch (hwkb::editText(press, noteText, kMaxNoteBytes)) {
    case hwkb::Edit::Edited:  requestUpdate(); return true;
    case hwkb::Edit::Submit:  /* Enter */ return true;
    case hwkb::Edit::Cancel:  /* Escape: what Back does */ return true;
    default:                  return false;
  }
}

void NotesActivity::loop() {
  if (keyboard.active() && !hwkb::linked()) {  // the keyboard went away
    RenderLock lock;  // render() reads it
    keyboard.update(false);
    requestUpdate();
  }
  ...
}
```

- `hwkb::Presence` turns on with the first printable key other than Space, so
  a page-turner remote (arrows, Space, Enter, volume) never counts as a
  keyboard. Use it to change the layout while a keyboard types: LEARN hides its
  on-screen keyboard on written questions and keeps an `ACCENTS` button for the
  accent page. Treat a lone Space with suspicion too: LEARN types one into a
  field only once Presence is on.
- `editText` has no cursor: it appends and erases at the end. Notes will want
  Left/Right and Delete; add them here, not in the app.
- `hwkb::editText` appends within a byte limit and erases whole UTF-8
  characters, so a field that also takes accents from an on-screen page stays
  valid.
- Keys that answer questions or pick things belong in the app's own pure rules,
  where host tests reach them: LEARN's are `learn::keyCommand` in `LearnCore`.
- The SDK sends one event per press. Holding a key does not repeat it.
- Keyboards send plain US ASCII; accents come from the app's own on-screen page.

## Pairing

Settings → Bluetooth, with the page-turner switch on: Scan, tap the keyboard.
Most keyboards pair with no code. One that asks for one gets "Type 123456 on the
keyboard, then Enter" in the menu's status line.

A newly paired device becomes the one books and Home reconnect. To give that
back to a page turner, hold its row in Paired Remotes (`bleturner::choose`).
A screen that takes typing reconnects any bonded device, so the keyboard does
not need to be the chosen one.

## Tests

- `lib/BlePageTurner/test`: `TypedKeyTest` (what types), `RadioVerdictTest.TypingScene`,
  `TypingTest` (the runtime in the Typing scene).
- `host-tests/hwkeyboard/run.sh`: `editText`, `Presence`, `pressFor`.
- An app's own key rules in its host tests (LEARN: `testKeyCommand`).
