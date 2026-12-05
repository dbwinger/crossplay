# LEARN v3 Stage 2 (Bluetooth Keyboard) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A BLE keyboard types answers, cards and deck names in LEARN, and drives multiple choice, true or false, flip cards and Next from the keys, without changing what a remote does in a book.

**Reusable by design (owner, 2026-12-05):** the keyboard is a module any app can plug into, Notes next. Three layers, none of them LEARN's: the radio scene in `lib/BlePageTurner` (any activity that says it takes typing), two virtual hooks on `Activity`, and `src/apps_local/ui/HwKeyboard` (a plain key type, "is a keyboard typing" tracking, and text-field editing). LEARN is the first user and owns only its key-to-intent table and its accent button. `docs/apps/hw-keyboard.md` says how an app adopts it.

**Architecture:** `lib/BlePageTurner` gains a fifth scene, `Where::Typing`, that LEARN reports while it is in front. In that scene the module starts the radio under the same heap rules, arms reconnect to *any* bonded device, and hands each decoded key to the host as a `TypedKey` (a character or a special key) through a new `Host::type` hook instead of turning it into page actions. The host routes it through `ActivityManager` to the activity in front. LEARN maps keys to its own intents with a pure function in `LearnCore`, hides the on-screen keyboard on written questions once the hardware keyboard has typed something, and keeps an accent page one tap away. The settings screen also shows a pairing passkey when a keyboard asks for one, which is the one gap in today's pairing flow.

**Tech Stack:** C++20 firmware (PlatformIO `sticky`, `simulator_x4_pro`), the SDK's `BleKeyboardHost` (NimBLE), GoogleTest for `lib/BlePageTurner/test`, plain-`g++` host tests for LEARN (`host-tests/learn`, `host-tests/ui`).

**Spec:** `docs/superpowers/specs/2026-12-01-learn-v3-design.md`, section "Stage 2: Bluetooth keyboard". Stage 1's plan (`2026-12-01-learn-v3-stage1.md`) is built and on `feature/learn-v3`.

## What the builder established first (spec: "whether pairing needs changes")

- **Pairing works through the existing screen.** Settings → Bluetooth scans, lists HID advertisers and pairs on a tap (`BleSettingsActivity.cpp:244`, `bleturner::pair`). Keyboards advertise HID (0x1812), so they appear. A paired device becomes the chosen one once it links (`Runtime.cpp`, `service()`).
- **One gap: the passkey.** The SDK pairs with IO capability *DisplayOnly* and MITM off (`BleKeyboardHost.cpp:630-632`). A keyboard that asks for MITM anyway gets Passkey Entry: the host "displays" 123456 (`onPassKeyDisplay`, line 564) and the user must type it on the keyboard. The SDK queues the number (`takePairingPasskey`), but neither the module nor the screen reads it, so such a keyboard silently fails to pair. Task 4 shows it.
- **The SDK already decodes characters.** `freeink::KeyEvent` carries `ch` (ASCII, Shift applied) and `special` (`HidKeymap.cpp`). The module's port throws both away (`SdkRadio.cpp`, `popKey` copies only `keycode`/`mods`). No SDK change is needed.
- **No auto-repeat.** The SDK deliberately emits one event per press (`BleKeyboardHost.cpp:783`): holding Backspace erases one character. Accepted; not worked around.
- **Reconnect targets only the chosen remote today.** `SdkRadio.cpp` maps `armBondedReconnect` to `armSelectedPeerReconnect(peerAddr)`. With a page turner chosen, a keyboard would never reconnect in LEARN, so the Typing scene arms the SDK's `armBondedReconnect(PickPolicy::First, nullptr)` instead: whichever bonded device advertises first.
- **Accents.** The SDK's keymap is US ASCII only; é and friends come from LEARN's accent page.

## Global Constraints

- American English in code, comments, docs and UI copy.
- Work on a new branch `feature/learn-keyboard` cut from `feature/learn-v3`. Never commit to `xteink`. No commits unless the owner asks; keep a ledger of finished tasks instead (owner's global rule).
- Reader behavior is unchanged: every existing test in `lib/BlePageTurner/test` passes unmodified except for the mechanical updates this plan names (the `Host` initializer, the renamed `beforeScreenChange` parameter).
- `Where::Typing` touches no saved JSON (`Config`, `ConfigJson` unchanged).
- Only `lib/BlePageTurner/src/SdkRadio.cpp` includes the SDK (`SourceContractTest`). Public headers stay SDK-free.
- Never log typed characters (they are the son's answers); log key counts or specials only.
- No bare `new`; `RenderLock` around every loop-side change to what `render()` reads; UI copy in `BleSettingsActivity` through `tr()` (LEARN's screens keep their existing hardcoded uppercase labels).
- Builds: `pio run -e sticky` with `PLATFORMIO_BUILD_FLAGS` unset; `pio run -e simulator_x4_pro` with it set (`docs/linux-setup.md`).
- BLE module tests: `cmake -S lib/BlePageTurner/test -B "$TMPDIR/bt" -G Ninja && cmake --build "$TMPDIR/bt" && ctest --test-dir "$TMPDIR/bt" --output-on-failure` (the first configure fetches googletest and ArduinoJson from github.com).

## Review Focus

1. **A page turner linked while LEARN is open** (the chosen remote, switched on): its arrows, Page Down, Enter, Space and volume keys must not type into a written answer or hide the on-screen keyboard. Pinned in Task 1 (`typedKeyFor` drops consumer usages) and Task 6 (`keyCommand`: specials other than Enter/Backspace/Tab/Escape do nothing; Space only types in a text field).
2. **Shortcuts:** Ctrl+C, Cmd+A, Alt+E must type nothing; Shift+a types "A". Pinned in Task 1.
3. **A keyboard that sleeps and drops the link mid-question:** the on-screen keyboard comes back on its own. Task 7, device check in Task 8.
4. **A refused radio start in LEARN** (heap short or in pieces) never restarts the device and never counts toward the reader's restart streak. Pinned in Tasks 2 and 3.
5. **The radio idle-stops in LEARN** (keyboard asleep for 30 s): a tap on the screen brings it back, while a key release in a book still does not (`TickTest.IdleStopsAfterThirtySeconds` keeps passing). Pinned in Task 3.

---

### Task 1: Typed keys through the port

**Files:**
- Modify: `lib/BlePageTurner/include/BlePageTurner.h` (types, `Host::type`)
- Modify: `lib/BlePageTurner/src/RadioPort.h` (`KeyPress` fields)
- Modify: `lib/BlePageTurner/src/SdkRadio.cpp` (`popKey` copies `ch`/`special`; `static_assert`s)
- Modify: `lib/BlePageTurner/src/NoRadio.cpp`, `lib/BlePageTurner/src/Runtime.cpp` (`kNoHost` gets `noType`)
- Modify: `lib/BlePageTurner/test/Fakes.h`, `Fakes.cpp` (`HostState::typed`, `typeResult`, `hostFns` entry)
- Modify: `src/main.cpp` `pageturner::host` initializer (temporary `type` returning false; Task 5 wires it)
- Create: `lib/BlePageTurner/test/TypedKeyTest.cpp`, add it to `BlePageTurnerPolicyTest` in `test/CMakeLists.txt`

**Interfaces (Produces):**
```cpp
namespace bleturner {
enum class TypedSpecial : uint8_t { None, Enter, Backspace, Tab, Escape, Delete, Left, Right, Up, Down, Home, End, PageUp, PageDown };
struct TypedKey { char ch = 0; TypedSpecial special = TypedSpecial::None; };
// Ctrl, Alt and GUI on either side: a key held with one is a shortcut, not typing. Shift (0x02, 0x20) types.
inline constexpr uint8_t kShortcutMods = 0xDD;
// The key to type, or {0, None} when the key types nothing: a shortcut, a non-printable without a
// special, a consumer usage. Printable is 0x20..0x7E.
constexpr TypedKey typedKeyFor(char ch, TypedSpecial special, uint8_t mods);
struct Host { ...; bool (*type)(const TypedKey&); ... };  // placed right after deliver
}
namespace bleturner::port { struct KeyPress { ...; char ch = 0; TypedSpecial special = TypedSpecial::None; }; }
```
`TypedSpecial`'s values equal `freeink::SpecialKey`'s; `SdkRadio.cpp` `static_assert`s at least `Enter`, `Escape` and `PageDown` and casts.

- [ ] **Step 1: Write the failing tests** in `TypedKeyTest.cpp`:
  - `TypedKey, PrintableTypes`: `typedKeyFor('a', None, 0).ch == 'a'`; `typedKeyFor('A', None, 0x02).ch == 'A'` (left Shift); same with `0x20`; `typedKeyFor(' ', None, 0).ch == ' '`.
  - `TypedKey, ShortcutsTypeNothing`: for mods `0x01, 0x04, 0x08, 0x10, 0x40, 0x80, 0x03`: `typedKeyFor('c', None, m)` gives `ch == 0 && special == None`; `typedKeyFor(0, Enter, 0x01)` also gives none.
  - `TypedKey, SpecialsPassThrough`: `typedKeyFor(0, Backspace, 0).special == Backspace`; same for `Escape`, `Tab`, `Right`.
  - `TypedKey, ConsumerAndControlTypeNothing`: `typedKeyFor(0, None, 0)` is none; `typedKeyFor('\x7f', None, 0)` and `typedKeyFor('\x1b', None, 0)` are none.
- [ ] **Step 2: Run the BLE tests.** Expected: build fails, `typedKeyFor` undeclared.
- [ ] **Step 3: Implement** the types and `typedKeyFor` in `BlePageTurner.h`; extend `KeyPress`; copy `ev.ch`/`ev.special` in `SdkRadio.cpp`; add `Host::type` and update the three `Host` initializers (`kNoHost` with a `noType` returning false, `fake::hostFns()` pushing into `host().typed` and returning `host().typeResult`, `main.cpp` with a placeholder returning false).
- [ ] **Step 4: Run the BLE tests.** Expected: all pass, the new four included.

### Task 2: The Typing scene in the radio's rules

**Files:**
- Modify: `lib/BlePageTurner/include/BlePageTurner.h` (`Where::Typing` appended; `Why::WifiOn` appended, comment "Wi-Fi is on (Typing only)")
- Modify: `lib/BlePageTurner/src/RadioPolicy.h` (`RadioInputs::wifiOn`, verdict cases)
- Test: `lib/BlePageTurner/test/RadioVerdictTest.cpp`, `RadioVerdictS3Test.cpp`

**Interfaces (Produces):** `RadioInputs::wifiOn` (default `false`). `radioVerdict` for `where == Where::Typing`:
- `Phase::Idle`, after the `enabled` and `storageBusy` checks: `!hasBond` → `NoBond`; `wifiOn` → `WifiOn`; `!pageShown` → `PageNotShown`; `idleStopped` → `IdleNoLink`; else `Ok`. (`bookIndexing` and `heldForBuild` are book concepts and are not read.)
- `Phase::BeforeStart`: stack fits → `Ok`, else `HeapLow` (never `HeapInPieces`: there is no book to restart into).
- `Phase::JustStarted`: largest block ≥ `minimumLargest` → `Ok`, else `HeapLow`.
- `Phase::Running`: `wifiOn` → `WifiOn`, checked after `enabled` and `storageBusy`; the rest unchanged.
Every other `where` gives exactly the answer it gives today.

- [ ] **Step 1: Write the failing tests** as rows in `RadioVerdictTest`'s table (Idle, X3 profile), with `where = Typing`, `hasBond = true`, `pageShown = true` as the base: base → `Ok`; `hasBond=false` → `NoBond`; `wifiOn` → `WifiOn`; `pageShown=false` → `PageNotShown`; `idleStopped` → `IdleNoLink`; `bookIndexing` → `Ok`; `heldForBuild` → `Ok`; `enabled=false` → `Off`; `storageBusy` → `StorageBusy`. Phase rows: BeforeStart with heap `{81920, 16384}` (enough bytes, no block) → `HeapLow`; with `{40000, 32768}` → `HeapLow`; JustStarted with largest 16384 → `HeapLow`; Running with `wifiOn` → `WifiOn`; Running Reader with `wifiOn` → `Ok` (unchanged). In `RadioVerdictS3Test`: Typing BeforeStart with the S3 Home heap `{124752, 81908}` → `Ok`.
- [ ] **Step 2: Run the BLE tests.** Expected: compile failure on `Where::Typing`.
- [ ] **Step 3: Implement** in `RadioPolicy.h` as specified.
- [ ] **Step 4: Run the BLE tests.** Expected: all pass.

### Task 3: The runtime serves the Typing scene

**Files:**
- Modify: `lib/BlePageTurner/src/Runtime.cpp`, `lib/BlePageTurner/src/RadioPort.h`, `SdkRadio.cpp`, `NoRadio.cpp`, `test/Fakes.h`, `test/Fakes.cpp`
- Modify: `lib/BlePageTurner/include/BlePageTurner.h` (rename `beforeScreenChange`'s `nextIsReader` to `nextKeepsRadio`, header comment says "a book, or a screen that types")
- Create: `lib/BlePageTurner/test/TypingTest.cpp` (in `BlePageTurnerRuntimeTest`), plus one case in `HomeStartTest.cpp`

**Interfaces:**
- Consumes: Task 1's `typedKeyFor`, `Host::type`, `KeyPress::ch/special`; Task 2's verdicts.
- Produces: `bool port::armAnyBondedReconnect();` (SDK: `armBondedReconnect(freeink::PickPolicy::First, nullptr)`; NoRadio: false; fake: `armCalls++`, `events.push_back("arm-any")`, returns `armResult`). `bool beforeScreenChange(uint32_t endTimeoutMs = 0, bool nextKeepsRadio = false);` same body.

Runtime changes, all in `tick()` unless named:
- `typing = s.where == Where::Typing`. The visit-reset block runs when `!(reader || home || typing)`, as for the other two.
- `inputsFor` copies `s.wifiOn`. The stop branch suspends on `Off`, `StorageBusy` **or `WifiOn`**.
- Idle re-arm, Typing only: `typing && config->enabled && s.localKey && radioIdleStopped` clears `radioIdleStopped` and `visit.attempted`. The reader path never reads `localKey`.
- Replace `std::atomic<bool> startFromHome` with `std::atomic<Where> startWhere`, stored from `s.where` before `startAsync()` and set to `Elsewhere` in `startSync()`; `heapInputs` uses it as `where`.
- New `serveTyping()`, called like `serveReader()` when `typing && !attemptInFlight && port::running()`: once per visit `port::armAnyBondedReconnect()` (log "Typing reconnect was not armed" on false); `port::poll()`; drain the raw ring; for each popped key with `pressed`, `typedKeyFor(key.ch, key.special, key.mods)`, skip none, `acted |= host->type(k)`. Returns `acted`, which `tick()` returns.
- `resetForTests()` resets `startWhere`.

- [ ] **Step 1: Write the failing tests** in `TypingTest.cpp` (fixture like `HomeStartTest`: enabled, `peerAddr` set, `queueStarts`; helper `typingScene(visit, shown)`):
  - `StartsOncePerVisitAfterThePaint`: not shown → `creates == 0`; shown → 1 and running; five more passes → still 1.
  - `ArmsAnyBondNotTheChosenOne`: after the start, `radio().events` contains `"arm-any"` and `armedAddr` is empty.
  - `DeliversTypedKeysAndCountsThemAsActivity`: queue five `KeyPress`es, set by field name (their first member is `keycode`, so no positional braces): `ch='h'`; `ch='i'`; `special=Backspace`; `ch='c', mods=0x01`; `ch='x', pressed=false`. One pass returns true and `host().typed` is exactly `h`, `i`, Backspace. `host().delivered` stays empty.
  - `NothingTypedReturnsFalse`: `typeResult = false` → the pass returns false.
  - `RawEdgesAreDrained`: with raw edges queued, after a pass `radio().raw` is empty and nothing was delivered.
  - `WifiStopsIt`: running, then a pass with `wifiOn` → not running.
  - `ATapWakesAnIdleRadio`: idle 30 s with nothing linked → stopped; a pass with `localKey` → `creates == 2`, running.
  - `ARefusalNeverRestarts`: heap `{81920, 16384}` for six visits → `beginCalls == 0`, `host().restarts == 0`.
  - `SleepStopsIt`: running, `beforeSleep(2000)` → true, not running.
  - In `HomeStartTest`: `IsKeptIntoTyping`: radio up at Home, `beforeScreenChange(0, true)` keeps it, then a Typing pass serves keys without a second `begin`.
- [ ] **Step 2: Run the BLE tests.** Expected: the new tests fail (no `arm-any`, nothing typed).
- [ ] **Step 3: Implement** the changes above and update callers of the renamed parameter (`ActivityManager.cpp:263` keeps its argument until Task 5).
- [ ] **Step 4: Run the BLE tests.** Expected: all pass, every pre-existing test unchanged.

### Task 4: Show the pairing passkey

**Files:**
- Modify: `RadioPort.h`, `SdkRadio.cpp` (`hid().takePairingPasskey`), `NoRadio.cpp` (false), `test/Fakes.h/.cpp` (`std::optional<uint32_t> passkey`, consumed on take)
- Modify: `BlePageTurner.h`, `Runtime.cpp`: `bool takePairingPasskey(uint32_t& out);` in the settings-screen block
- Modify: `src/activities/settings/BleSettingsActivity.h/.cpp`; `lib/I18n/translations/english.yaml`
- Test: one case in `RequestConnectTest.cpp`

**Interfaces (Produces):** `bleturner::takePairingPasskey(uint32_t&)`; i18n key `STR_BT_TYPE_PASSKEY: "Type %06lu on the keyboard, then Enter"`.

- [ ] **Step 1: Write the failing test** `PasskeyIsTakenOnce`: fake passkey 123456 → `takePairingPasskey(out)` true with `out == 123456`, a second call false.
- [ ] **Step 2: Run the BLE tests.** Expected: compile failure.
- [ ] **Step 3: Implement** the pass-through. In `BleSettingsActivity`: a `uint32_t passkey` member (0 = none); `loop()` takes it and requests an update; it clears when `status().connected` or a new scan or pair starts; while set, the Scan row's subtitle is `snprintf` of `tr(STR_BT_TYPE_PASSKEY)` with the number. Run `python scripts/gen_i18n.py lib/I18n/translations lib/I18n/`.
- [ ] **Step 4: Run the BLE tests, then `pio run -e sticky`.** Expected: tests pass; build SUCCESS.

### Task 5: Route typed keys to the activity in front, and the shared keyboard module

**Files:**
- Create: `src/apps_local/ui/HwKeyboard.h/.cpp` (pure: no bleturner, no renderer), `src/apps_local/ui/HwKeyboardLink.h/.cpp` (firmware glue over `BlePageTurner.h`)
- Create: `host-tests/hwkeyboard/run.sh`, `host-tests/hwkeyboard/test_hwkeyboard.cpp`
- Modify: `src/activities/Activity.h` (forward-declare `namespace bleturner { struct TypedKey; }`)
- Modify: `src/activities/ActivityManager.h/.cpp`
- Modify: `src/main.cpp` (scene and host)

**Interfaces (Produces):**
```cpp
// Activity
virtual bool acceptsTyping() const { return false; }               // in front, it takes a Bluetooth keyboard
virtual bool onTypedKey(const bleturner::TypedKey&) { return false; }  // main loop, no lock held
// ActivityManager
bool isForegroundTypingShown() const;  // no pending action, current acceptsTyping(), its own frame painted (as isForegroundHomeShown)
bool typeKey(const bleturner::TypedKey& key);  // false unless isForegroundTypingShown(); else currentActivity->onTypedKey(key)
```
- `main.cpp`: `scene.where` is `Reader`, else `Typing` when `isForegroundTypingShown()`, else `Home`, else `Elsewhere`; `pageShown` also true for Typing; `scene.localKey = gpio.wasAnyReleased() || gpio.wasTouchActivity()`; `pageturner::type` calls `activityManager.typeKey`.
- `ActivityManager.cpp:263`: `nextKeepsRadio = pendingActivity && (pendingActivity->isReaderActivity() || pendingActivity->acceptsTyping())`.

The shared module:
```cpp
namespace hwkb {  // HwKeyboard.h: <cstdint>, <string> only
enum class Key : uint8_t { Char, Enter, Backspace, Tab, Escape, Left, Right, Up, Down, Other };
struct Press { Key key = Key::Other; char ch = 0; };  // ch set only for Key::Char
// Whether a hardware keyboard is typing on the current link: a printable key marks it, a dropped
// link clears it. A page-turner remote sends no printable keys, so it never counts.
class Presence {
 public:
  void saw(const Press& press);
  bool update(bool linked);  // true when active() changed
  bool active() const;
};
enum class Edit : uint8_t { None, Edited, Refused, Submit, NextField, Cancel };
// One key applied to a text field: Char appends within maxBytes (Refused past it), Backspace erases one
// UTF-8 character (None on empty), Enter → Submit, Tab → NextField, Escape → Cancel, the rest None.
Edit editText(const Press& press, std::string& text, size_t maxBytes);
}
namespace hwkb {  // HwKeyboardLink.h: firmware only
Press pressFor(const bleturner::TypedKey& key);  // Delete → Other; Home/End/PageUp/PageDown → Other
bool linked();                                   // bleturner::status().connected
}
```

- [ ] **Step 1: Write the failing tests** in `test_hwkeyboard.cpp` (same `CHECK` harness as `host-tests/learn`): `editText` appends `'a'`, refuses at the limit leaving the text unchanged, erases a whole `é` (two bytes) on Backspace, returns `None` for Backspace on empty, `Submit`/`NextField`/`Cancel` for Enter/Tab/Escape, `None` for `Left`; `Presence` starts inactive, `saw` of `Enter` keeps it inactive, `saw` of a `Char` makes it active, `update(true)` then reports no change, `update(false)` reports a change and clears it.
- [ ] **Step 2: Run** `host-tests/hwkeyboard/run.sh`. Expected: compile failure.
- [ ] **Step 3: Implement** `HwKeyboard.cpp` (uses `utf8RemoveLastChar` from `lib/Utf8`), `HwKeyboardLink.cpp`, then the `Activity`, `ActivityManager` and `main.cpp` wiring above.
- [ ] **Step 4: Run** `host-tests/hwkeyboard/run.sh`. Expected: pass.
- [ ] **Step 5: Build** `pio run -e sticky` and `pio run -e simulator_x4_pro`. Expected: both SUCCESS. (No host test reaches `ActivityManager`; Task 7's device run covers the wiring.)

### Task 6: LEARN's key map (pure)

**Files:** Modify `src/apps_local/learn/LearnCore.h/.cpp`, `host-tests/learn/test_learn.cpp`.

**Interfaces (Produces):**
```cpp
namespace learn {
// Keys are the shared module's (src/apps_local/ui/HwKeyboard.h, included by relative path so LearnCore stays
// freestanding); host-tests/learn/run.sh compiles HwKeyboard.cpp alongside.
// The screen in front, as far as a keyboard is concerned.
enum class KeyScreen : uint8_t { Text, Choice, TrueFalse, FlipFront, FlipBack, Answered, Browse };
enum class KeyIntent : uint8_t { None, Type, Erase, Submit, NextField, Back, Pick, True, False, Flip, GotIt, StillLearning, Confirm };
struct KeyCommand { KeyIntent intent = KeyIntent::None; int value = 0; };
KeyCommand keyCommand(KeyScreen screen, const hwkb::Press& press, int optionCount);
}
```
Rules (spec "LEARN's key handling"), keys named by `hwkb::Key`: `Escape` → `Back` everywhere. `Text`: `Char` → `Type` with `value = ch`; `Backspace` → `Erase`; `Enter` → `Submit`; `Tab` → `NextField`. `Choice`: `'1'`..`'0'+optionCount` → `Pick` with `value = ch - '1'`. `TrueFalse`: `t`/`T` → `True`, `f`/`F` → `False`. `FlipFront`: `' '` or `Enter` → `Flip`. `FlipBack`: `'1'` → `GotIt`, `'2'` → `StillLearning`. `Answered` (a verdict or the recap is up): `Enter` → `Confirm`. Everything else → `None`.

- [ ] **Step 1: Write the failing test** `testKeyCommand`, one `CHECK` per rule above plus: `Choice` with `optionCount = 3` and `'4'` → `None`; `'0'` → `None`; `Text` with `Other` → `None`; `Choice` with `Enter` → `None`; `Browse` with `Char 'a'` and `Enter` → `None`; `FlipBack` with `' '` → `None`; `TrueFalse` with `'1'` → `None`. Add it to `main()`.
- [ ] **Step 2: Run** `host-tests/learn/run.sh`. Expected: compile failure, `keyCommand` undeclared.
- [ ] **Step 3: Implement** `keyCommand` in `LearnCore.cpp`.
- [ ] **Step 4: Run** `host-tests/learn/run.sh`. Expected: all checks pass.

### Task 7: LEARN takes the keyboard

**Files:**
- Modify: `src/apps_local/learn/LearnActivity.h/.cpp`
- Modify: `src/apps_local/learn/LearnScreens.h/.cpp` (`ActionAccents = 638`; `StudyModel::accentKey`)
- Test: `host-tests/ui/test_ui.cpp` (LEARN written screen)

**Interfaces:**
- Consumes: Task 5's `acceptsTyping`/`onTypedKey`, Task 6's `keyCommand`, `bleturner::status().connected`.
- Produces in `LearnActivity`: `bool acceptsTyping() const override { return true; }`, `bool onTypedKey(const bleturner::TypedKey&) override`; members `hwkb::Presence keyboardPresence`, `bool accentsOpen = false`; helpers extracted from existing code so the buttons and the keys share one path: `void pressBack()` (the `Button::Back` block of `loop()`, which takes `RenderLock` itself except for the deck list's `shelf::leave`), `void pressConfirm()` (the `Button::Confirm` block), `std::string* focusedText(size_t& limit)` and `void submitField()` (the halves of `handleKey`).

Behavior:
- `onTypedKey` converts the key with `hwkb::pressFor`, derives `KeyScreen` from `view`, `study.phase()`, the question type, `answered`, `retyping` and `flipped` (Editor, Name and an unanswered or retyping written question are `Text`; DeckDone and the non-study views are `Browse`), and acts under `RenderLock`: in a `Text` screen the key goes through `hwkb::editText` on `focusedText()` (`Submit` → `submitField()`, `NextField` flips `editFocus` in the editor only, `Cancel` → `pressBack()`); otherwise `Back` → `pressBack()`, `Pick` → `choose`, `True`/`False` → `answerTrueFalse`, `Flip` → `flip`, `GotIt`/`StillLearning` → `selfGrade`, `Confirm` → `pressConfirm()`. Returns true unless the intent was `None`.
- `hwkb::Presence keyboardPresence` replaces a bare flag: `saw()` on every press; `loop()` calls `update(hwkb::linked())` and requests an update when it changed.
- `keyboardVisible()`: Editor and Name always; a written question that is asking `&& (!keyboardPresence.active() || accentsOpen)`.
- With the keyboard hidden on a written question, `buildWritten` gets `accentKey = true` and draws a footer button labeled "ÁÉ" with `ActionAccents` where the keyboard would be (when not yet answered). Tapping it sets `accentsOpen` and `kb.page = Accents`. On the accent page, the `kKeyAccents` ("ABC") key closes it (`accentsOpen = false`) instead of switching to letters while `keyboardPresence.active()`. `show()` and `resetQuestion()` clear `accentsOpen`.

- [ ] **Step 1: Write the failing UI test** in `test_ui.cpp`, next to the existing LEARN written-screen tests: a written `StudyModel` at 480×800 with `keyboardTop = 0`, `accentKey = true`, a 200-byte prompt and 64-byte typed text builds without overlap and registers exactly one `ActionAccents` hit; with `answered = true` it registers none.
- [ ] **Step 2: Run** `host-tests/ui/run.sh`. Expected: compile failure on `accentKey`.
- [ ] **Step 3: Implement** the screen change, then the activity changes above.
- [ ] **Step 4: Run** `host-tests/ui/run.sh` and `host-tests/learn/run.sh`. Expected: pass.
- [ ] **Step 5: Build and look.** `pio run -e simulator_x4_pro`, then a `sim-shot.sh` of a written question (on-screen keyboard as before; no BLE in the simulator) and of the deck list. If the "ÁÉ" label draws as boxes in a test render of the label face, label it "ACCENTS" instead. Then `pio run -e sticky`. Expected: SUCCESS, screens unchanged from stage 1 without a keyboard.

### Task 8: Docs, the full suite, and the device

**Files:** Create `docs/apps/hw-keyboard.md` (how an app takes a Bluetooth keyboard: override `acceptsTyping`/`onTypedKey`, `hwkb::pressFor`, `Presence`, `editText`; what the radio does in the Typing scene; Notes as the worked example of what to add). Modify `docs/apps/learn.md` (a "Bluetooth keyboard" section: pair in Settings → Bluetooth with the page-turner switch on, type the passkey if one is shown, the key table from Task 6, turn a page turner off to type, a tap on the screen wakes an idle radio, holding a key does not repeat); `docs/linux-setup.md:117` (stage 2 built); the spec's Status line; the top comment of `BlePageTurner.h` (the Typing scene).

- [ ] **Step 1: Run everything.** BLE tests, `host-tests/learn/run.sh`, `host-tests/ui/run.sh`, `pio run -e sticky`, `pio run -e simulator_x4_pro`. Expected: all pass, all SUCCESS.
- [ ] **Step 2: Hand the owner the device checklist** (needs a BLE keyboard): flash `sticky`; pair the keyboard (note whether a passkey appeared); in LEARN answer a written question from the keyboard (the on-screen keyboard hides after the first letter), use "ÁÉ" for an accent, 1–4 on multiple choice, T/F, Space/1/2 on flip cards, Enter for Next and on the recap, Escape back to the deck list; add a card with Tab between fields; turn the keyboard off mid-question (the on-screen keyboard returns); leave it 30 s, tap the screen, type again; sleep and wake in LEARN; then open a book with the page turner and confirm page turns work as before.
- [ ] **Step 3: Ask the owner** whether to add a keyboard section to the son's published guide ("Sticky Quiz Decks") and whether to commit.
