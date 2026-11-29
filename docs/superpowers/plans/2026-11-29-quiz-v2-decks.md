# Quiz v2: Decks and On-Device Editing Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn Quiz into a multi-deck app with on-device card editing, per-deck saved progress, and a Dutch/French accent page.

**Architecture:** Rules stay freestanding in `QuizCore` (host-tested); a new `QuizStore` owns every SD read and write; a new `QuizKeyboard` owns the three keyboard pages; `QuizScreens` gains one builder per screen; `QuizActivity` becomes a view state machine over those. Decks are `/quiz/<name>.tsv`; progress is `/quiz/.progress/<name>.json` keyed by card fingerprints.

**Tech Stack:** C++20 on ESP32-S3 (PlatformIO, pioarduino), FreeInkUI via the fork's Toybox layer, `HalStorage`, ArduinoJson, `lib/Utf8`.

**Spec:** `docs/superpowers/specs/2026-11-29-quiz-v2-decks-design.md`

## Global Constraints

- All new code in `src/apps_local/quiz/`; prefix every file `Quiz`.
- SD access only through `Storage` (`HalStorage`); no SdFat.
- Allocation through `makeUniqueNoThrow` or containers with `.reserve()`; no bare `new`.
- UI words are uppercase literals in the screens (fork convention), copied exactly from the spec: `QUIZ`, `NEW DECK`, `STUDY`, `CONTINUE`, `CARDS`, `RENAME`, `DELETE DECK`, `ALL LEARNED`, `RESTART`, `NO CARDS YET`, `CAN'T EDIT`, `ADD CARD`, `EDIT CARD`, `NEW CARD`, `TERM`, `DEFINITION`, `SAVE`, `DELETE`, `REQUIRED`, `DISCARD CHANGES?`, `DELETE THIS CARD?`, `NAME`, `NAME TAKEN`, `BACK TO DECK`, `<n> OF <m> LEARNED`, `DELETE <NAME>? <n> CARDS`, keyboard keys `ÁÉ` / `ABC`.
- Limits: term 64 bytes, definition 200 bytes, deck name 32 bytes, 1000 cards per deck, 512KB read cap per deck file, 200 decks.
- Fingerprint: 64-bit FNV-1a of `term + "\t" + definition`, stored as 16 lowercase hex digits.
- Scheduling constants unchanged: `kRetryGap = 3`, `kPromoteGap = 5`.
- Back always goes up one level; from the deck list it calls `shelf::leave`.
- Host tests: `host-tests/quiz/run.sh` (new) and `host-tests/ui/run.sh`; both must pass before each commit that touches what they cover.
- Simulator builds use the session env (`PLATFORMIO_BUILD_FLAGS` with the strlcpy shim, SDL wrapper on PATH); device builds use `pio run -e sticky`.

## Review Focus

1. **A deck file that fails to load must never be written.** An oversized, unreadable or card-capped deck: every write path (add, edit, delete, rename, first-run seeding) refuses. `readOnly` is checked per failure kind in Task 4 Step 3, and the file is compared before/after a visit in Task 7 Step 5.
2. **Leaving mid-study resumes exactly.** Leave with a question unanswered → same question on return; leave after answering, before NEXT → the next question, no repeat. Tests in Task 3.
3. **Typing accents and erasing them.** Backspace after `é` removes both bytes; the 64/200/32-byte limits never cut a character in half. Tests in Task 2.
4. **Editing a learned card resets only that card.** Learned count drops by one, the edited card comes back as multiple choice, nothing else changes. Test in Task 3.
5. **Names the SD card cannot hold.** `a/b`, `.hidden`, `name.`, `name `, and a case-only duplicate (`spanish` beside `Spanish`) are refused with the right message. Tests in Task 2.

---

## File Structure

| File | Responsibility |
| --- | --- |
| `QuizCore.h/.cpp` (modify) | Cards, parsing/serializing, fingerprints, accent-folded grading, UTF-8 edit helpers, name validation, `Session` with save/restore. Freestanding. |
| `QuizStore.h/.cpp` (create) | Every SD operation: list/load/save/rename/delete decks, progress JSON, first-run seed, `.tmp` recovery. |
| `QuizKeyboard.h/.cpp` (create) | Letters/symbols/accents pages, the `ÁÉ` key, applying a key press to a text field. |
| `QuizScreens.h/.cpp` (modify) | One `build*` function per screen over a model. Freestanding. |
| `QuizActivity.h/.cpp` (modify) | View state machine, input routing, wiring store ↔ session ↔ screens. |
| `host-tests/quiz/run.sh`, `test_quiz.cpp` (create) | Core tests. |
| `host-tests/ui/run.sh`, `test_ui.cpp` (modify) | Screen tests. |

---

### Task 1: Deck parsing, serializing and fingerprints

**Files:**
- Modify: `src/apps_local/quiz/QuizCore.h`, `src/apps_local/quiz/QuizCore.cpp`
- Create: `host-tests/quiz/run.sh`, `host-tests/quiz/test_quiz.cpp`

**Interfaces:**
- Produces:
  - `constexpr size_t kMaxCards = 1000; constexpr size_t kMaxDeckBytes = 512 * 1024;`
  - `struct ParsedDeck { std::vector<Card> cards; bool truncated = false; };`
  - `ParsedDeck parseDeck(const std::string& text);` (replaces v1's signature; `truncated` is true when a further valid card line existed past `kMaxCards`)
  - `std::string serializeDeck(const std::vector<Card>& cards);` (`term\tdefinition\n` per card)
  - `uint64_t fingerprint(const Card& card);` and `std::string fingerprintHex(uint64_t);` / `bool parseFingerprintHex(const std::string&, uint64_t&);`

- [ ] **Step 1: Create the host test harness** — `run.sh` modelled on `host-tests/weather/run.sh`: compile `-std=c++17 -O2 -Wall -Wextra -Werror -I../../lib/Utf8 ../../lib/Utf8/Utf8.cpp ../../src/apps_local/quiz/QuizCore.cpp test_quiz.cpp` and run it. `test_quiz.cpp` uses the `CHECK`/`CHECK_EQ_STR` macros and `main()` pattern from `host-tests/weather/test_weather.cpp`.

- [ ] **Step 2: Write the failing tests**

```cpp
void testParseAndSerialize() {
  const ParsedDeck d = parseDeck("één\tone\n\nbad\n cœur \t heart \r\n");
  CHECK(d.cards.size() == 2 && !d.truncated);
  CHECK_EQ_STR(d.cards[1].term, "cœur");
  CHECK_EQ_STR(serializeDeck(d.cards), "één\tone\ncœur\theart\n");
  CHECK(parseDeck(serializeDeck(d.cards)).cards.size() == 2);
}
void testTruncation() {
  std::string big;
  for (int i = 0; i < 1001; ++i) big += "t" + std::to_string(i) + "\td\n";
  CHECK(parseDeck(big).truncated && parseDeck(big).cards.size() == 1000);
  big.erase(big.rfind("t1000"));
  CHECK(!parseDeck(big).truncated);  // exactly 1000 is not truncated
}
void testFingerprint() {
  CHECK(fingerprint({"a", "b"}) == fingerprint({"a", "b"}));
  CHECK(fingerprint({"a", "b"}) != fingerprint({"a", "c"}));
  CHECK(fingerprint({"ab", ""}) != fingerprint({"a", "b"}));
  uint64_t back = 0;
  CHECK(parseFingerprintHex(fingerprintHex(0x00ab00000000cdefULL), back) && back == 0x00ab00000000cdefULL);
  CHECK_EQ_STR(fingerprintHex(0x1ULL), "0000000000000001");
  CHECK(!parseFingerprintHex("xyz", back));
}
```

- [ ] **Step 3: Run** `host-tests/quiz/run.sh` — expected: compile errors (`ParsedDeck`, `serializeDeck`, `fingerprint` undefined).
- [ ] **Step 4: Implement** in `QuizCore`. FNV-1a 64: offset `0xcbf29ce484222325`, prime `0x100000001b3`, over the bytes of term, `'\t'`, definition. Update v1's `QuizActivity::loadDeck` call site to `.cards` so the firmware still builds.
- [ ] **Step 5: Run** `host-tests/quiz/run.sh` — expected: all pass.
- [ ] **Step 6: Commit** `feat(quiz): deck serialize, fingerprints, 1000-card cap`

---

### Task 2: Accent-folded grading, UTF-8 editing, name validation

**Files:**
- Modify: `src/apps_local/quiz/QuizCore.h/.cpp`, `host-tests/quiz/test_quiz.cpp`

**Interfaces:**
- Produces:
  - `std::string foldAnswer(const std::string& s);` lowercase, letters/digits only, accents folded: `utf8DecomposedBase` for precomposed letters, plus `œ→oe`, `Œ→oe`, `æ→ae`, `Æ→ae`, `ß→ss`.
  - `bool answersMatch(const std::string& typed, const std::string& expected);` (now accent-folded)
  - `bool accentsDiffer(const std::string& typed, const std::string& expected);` true when they match only after accent folding (drives the "show the spelling" note).
  - `bool appendLimited(std::string& text, const char* utf8, size_t maxBytes);` false (and unchanged) if it would exceed `maxBytes`.
  - `void eraseLastChar(std::string& text);` removes one whole UTF-8 character (wrap `utf8RemoveLastChar`).
  - `constexpr size_t kMaxTermBytes = 64, kMaxDefinitionBytes = 200, kMaxNameBytes = 32;`
  - `enum class NameError : uint8_t { None, Empty, TooLong, BadChar, LeadingDot, BadEnding, Taken };`
  - `NameError validateDeckName(const std::string& name, const std::vector<std::string>& existing, const std::string& current = "");` trims first; `current` is the deck being renamed (not "taken" by itself); `Taken` compares with ASCII case folded.
  - `const char* nameErrorText(NameError);` → `""`, `"NAME REQUIRED"`, `"NAME TOO LONG"`, `"NAME CAN'T USE / \\ : * ? \" < > |"`, `"NAME CAN'T START WITH ."`, `"NAME CAN'T END WITH . OR SPACE"`, `"NAME TAKEN"`.

- [ ] **Step 1: Write the failing tests**

```cpp
void testAccentGrading() {
  CHECK(answersMatch("een", "één") && answersMatch("èèn", "één") && answersMatch("ÉÉN", "één"));
  CHECK(answersMatch("coeur", "cœur") && answersMatch("strasse", "straße"));
  CHECK(!answersMatch("eens", "één") && !answersMatch("", "één"));
  CHECK(accentsDiffer("een", "één") && !accentsDiffer("één", "één") && !accentsDiffer("Één!", "één"));
}
void testUtf8Editing() {
  std::string t = "caf";
  CHECK(appendLimited(t, "é", 64)); CHECK_EQ_STR(t, "café");
  eraseLastChar(t); CHECK_EQ_STR(t, "caf");
  std::string full(63, 'a');
  CHECK(!appendLimited(full, "é", 64) && full.size() == 63);  // 2 bytes would make 65
  CHECK(appendLimited(full, "b", 64) && full.size() == 64);
}
void testNames() {
  const std::vector<std::string> have = {"Spanish", "Bio 101"};
  CHECK(validateDeckName("Dutch", have) == NameError::None);
  CHECK(validateDeckName("  ", have) == NameError::Empty);
  CHECK(validateDeckName("spanish", have) == NameError::Taken);
  CHECK(validateDeckName("Spanish", have, "Spanish") == NameError::None);  // renaming to itself
  CHECK(validateDeckName("a/b", have) == NameError::BadChar);
  CHECK(validateDeckName(".hidden", have) == NameError::LeadingDot);
  CHECK(validateDeckName("name.", have) == NameError::BadEnding);
  CHECK(validateDeckName(std::string(33, 'x'), have) == NameError::TooLong);
  CHECK(validateDeckName("Français", have) == NameError::None);
}
```

`validateDeckName` trims before checking, so `"name "` is checked as `"name"` and passes. The editor stores the trimmed name.

- [ ] **Step 2: Run** `host-tests/quiz/run.sh` — expected: compile errors.
- [ ] **Step 3: Implement** the functions above in `QuizCore`.
- [ ] **Step 4: Run** `host-tests/quiz/run.sh` — expected: all pass (v1's `answersMatch` tests, if any, still pass).
- [ ] **Step 5: Commit** `feat(quiz): accent-tolerant grading, UTF-8 edits, deck names`

---

### Task 3: Session save, restore and duplicates

**Files:**
- Modify: `src/apps_local/quiz/QuizCore.h/.cpp`, `host-tests/quiz/test_quiz.cpp`

**Interfaces:**
- Consumes: `fingerprint` (Task 1).
- Produces:
  - `std::vector<int> uniqueCards(const std::vector<Card>& cards);` indices of the first card for each fingerprint, in deck order. Sessions run over these "study cards".
  - `struct Progress { std::vector<uint64_t> learned; std::vector<std::pair<uint64_t, Mode>> queue; int answered = 0; int right = 0; };`
  - `void Session::restore(const std::vector<uint64_t>& prints, const Progress& saved, uint32_t seed);` `prints[i]` is study card i's fingerprint. Applies the spec's resume rules: drop unknown fingerprints from `learned` and `queue`; append every study card neither learned nor queued as `Mode::Choice`, in order; an empty `saved` behaves like v1's `start` (shuffled).
  - `Progress Session::snapshot(const std::vector<uint64_t>& prints, bool answeredPending) const;` when `answeredPending`, the current item is omitted (the "as if NEXT" rule; `grade()` already scheduled its follow-up).
  - `bool Session::complete() const;` all study cards learned and the queue finished.
  - `int learnedCount(const std::vector<uint64_t>& prints, const Progress& saved);` for the deck list, without building a session.
  - `Session` tracks learned per study card (`std::vector<bool>`); `learned()` counts it.

- [ ] **Step 1: Write the failing tests**

```cpp
// helper: answer every question right until the session is complete
void testResumeUnanswered() {
  std::vector<uint64_t> p = {11, 22, 33};
  Session s; s.restore(p, {}, 7);
  const int first = s.current().card;
  Progress saved = s.snapshot(p, false);
  Session t; t.restore(p, saved, 99);
  CHECK(t.current().card == first);
}
void testResumeAfterAnswerSkipsIt() {
  std::vector<uint64_t> p = {11, 22, 33};
  Session s; s.restore(p, {}, 7);
  const int first = s.current().card;
  s.grade(true);  // promoted copy lands at the end: 3 cards < kPromoteGap
  Progress saved = s.snapshot(p, true);
  Session t; t.restore(p, saved, 99);
  CHECK(t.current().card != first);
  CHECK(saved.queue.back().first == p[first] && saved.queue.back().second == Mode::Written);
  CHECK(saved.answered == 1 && saved.right == 1);
}
void testEditedCardResets() {
  std::vector<uint64_t> p = {11, 22};
  Progress saved; saved.learned = {11, 22};
  std::vector<uint64_t> edited = {11, 99};   // card 1's text changed
  Session t; t.restore(edited, saved, 1);
  CHECK(t.learned() == 1 && !t.finished());
  CHECK(t.current().card == 1 && t.current().mode == Mode::Choice);
  CHECK(learnedCount(edited, saved) == 1);
}
void testDeletedAndNewCards() {
  Progress saved; saved.learned = {11}; saved.queue = {{22, Mode::Written}, {33, Mode::Choice}};
  std::vector<uint64_t> now = {11, 22, 44};  // 33 deleted, 44 new
  Session t; t.restore(now, saved, 1);
  CHECK(t.current().card == 1 && t.current().mode == Mode::Written);  // 22 resumes as written
  Progress again = t.snapshot(now, false);
  CHECK(again.queue.size() == 2 && again.queue[1].first == 44 && again.queue[1].second == Mode::Choice);
}
void testCompleteAndDuplicates() {
  std::vector<Card> cards = {{"a", "1"}, {"b", "2"}, {"a", "1"}};
  CHECK(uniqueCards(cards).size() == 2);
  Progress saved; saved.learned = {fingerprint(cards[0]), fingerprint(cards[1])};
  std::vector<uint64_t> p = {fingerprint(cards[0]), fingerprint(cards[1])};
  Session t; t.restore(p, saved, 1);
  CHECK(t.complete() && t.learned() == 2);
}
```

- [ ] **Step 2: Run** `host-tests/quiz/run.sh` — expected: compile errors.
- [ ] **Step 3: Implement.** `restore` replaces `start` as the entry point; keep `start(int, uint32_t)` as `restore` with synthetic prints only if something still calls it, otherwise delete it.
- [ ] **Step 4: Run** `host-tests/quiz/run.sh` — expected: all pass, including v1's seed sweep (adapt it to `restore`).
- [ ] **Step 5: Commit** `feat(quiz): resumable sessions keyed by card fingerprints`

---

### Task 4: QuizStore (SD card)

**Files:**
- Create: `src/apps_local/quiz/QuizStore.h`, `src/apps_local/quiz/QuizStore.cpp`

**Interfaces:**
- Consumes: `ParsedDeck`, `parseDeck`, `serializeDeck`, `sampleDeck`, `Progress`, `fingerprintHex`/`parseFingerprintHex`.
- Produces (namespace `quizstore`):
  - `std::vector<std::string> listDecks();` creates `/quiz` and `/quiz/.progress` if missing; recovers orphan `.tsv.tmp` files whose `.tsv` is missing (rename to `.tsv`); if no decks remain, writes `Capitals.tsv` from `sampleDeck()`; returns names (without `.tsv`) sorted with ASCII case folded, at most 200.
  - `struct LoadedDeck { std::vector<quiz::Card> cards; bool readOnly = false; };`
  - `LoadedDeck loadDeck(const std::string& name);` 0-byte file → empty, editable. `readFileToString` failure (oversize, OOM, I/O) → `readOnly = true`, no cards. `parseDeck(...).truncated` → `readOnly = true`, the 1000 cards kept for study.
  - `bool saveDeck(const std::string& name, const std::vector<quiz::Card>& cards);` writes `<path>.tmp` then `Storage.replaceFile(tmp, path)`.
  - `bool loadProgress(const std::string& name, quiz::Progress& out);` false (and `out` empty) when missing or unparsable.
  - `bool saveProgress(const std::string& name, const quiz::Progress& p);` JSON per spec: `{"v":1,"learned":[hex...],"queue":[[hex,"c"|"w"],...],"answered":n,"right":n}`, via ArduinoJson, same `.tmp` + `replaceFile`.
  - `void deleteProgress(const std::string& name);`
  - `bool renameDeck(const std::string& from, const std::string& to);` renames `.tsv` and, if present, `.json`.
  - `bool deleteDeck(const std::string& name);` removes both.
  - Paths: `/quiz/<name>.tsv`, `/quiz/.progress/<name>.json`.

- [ ] **Step 1: Implement** the functions. Log every failure with `LOG_ERR("QUIZ", ...)`. `readOnly` decks are refused by the caller (Task 7/8), not here — but `saveDeck` must never be reached for one; Task 7 asserts it.
- [ ] **Step 2: Build the simulator** (`pio run -e simulator_x4_pro`) — expected: success.
- [ ] **Step 3: Seed and check on the simulator's card** — write `fs_agent/quiz/Big.tsv` with 1001 lines, `fs_agent/quiz/Empty.tsv` with 0 bytes, and a temporary `LOG_INF` in `QuizActivity::onEnter` that calls `listDecks()` and `loadDeck` on each and logs `name/cards/readOnly`. Run `./scripts_local/sim-shot.sh` into Quiz; expected log: `Big 1000 1`, `Empty 0 0`, `Capitals` absent (decks exist). Delete `fs_agent/quiz/*`, rerun: `Capitals 8 0` and the file exists. Remove the temporary logging.
- [ ] **Step 4: Commit** `feat(quiz): deck and progress storage`

---

### Task 5: Quiz keyboard with the accent page

**Files:**
- Create: `src/apps_local/quiz/QuizKeyboard.h`, `src/apps_local/quiz/QuizKeyboard.cpp`
- Modify: `host-tests/ui/run.sh`, `host-tests/ui/test_ui.cpp`

**Interfaces:**
- Consumes: `appendLimited`, `eraseLastChar` (Task 2); `toybox::drawSearchKeyboard`, `toybox::searchKeyboardRect`, `toybox::SearchKeyboardTable` (`ui/ToyboxKeyboard.h`).
- Produces (namespace `quizkb`):
  - `enum class Page : uint8_t { Letters, Symbols, Accents };`
  - `constexpr int16_t kKeyAccents = -20;` the `ÁÉ`/`ABC` key: `KeyKind::Normal`, `output = nullptr`.
  - `struct KeyboardState { Page page = Page::Letters; bool shifted = false; freeink::ui::KeyboardLayoutBuffer buffer; };`
  - `const freeink::ui::KeyboardLayout& layoutFor(KeyboardState& s);` Letters/Symbols: `buildKeyboardLayout(buffer, QwertyEn, shifted, symbols)` with the bottom row replaced by one that adds the `ÁÉ` key beside the mode key. Accents: static tables. Row 1 `é è ê ë à ç ï ö ü ô`; row 2 `â ä á î í ì ó ò û ù`; row 3 shift, `ú ÿ œ æ ñ`, backspace; bottom row `ABC` (kKeyAccents), space, GO. Shifted gives the capitals, including `Œ Æ Ÿ`. Key ids for accent letters: 2000 + index.
  - `enum class KeyResult : uint8_t { Edited, Ignored, Submit, Relayout };`
  - `KeyResult applyKey(KeyboardState& s, std::string& text, int value, size_t maxBytes);` shift/mode/`ÁÉ` → `Relayout`; GO → `Submit`; backspace → `eraseLastChar`; text keys → `appendLimited` (and un-shift after one letter, as v1 does).
  - `void draw(const GfxRenderer& r, KeyboardState& s, freeink::ui::ActionId keyAction, toybox::SearchKeyboardTable& table);`
  - `freeink::ui::Rect rect(const GfxRenderer& r, KeyboardState& s);`

- [ ] **Step 1: Write the failing UI tests** (add `QuizKeyboard.cpp` and `QuizCore.cpp` to `host-tests/ui/run.sh`):

```cpp
void testQuizAccentPage() {
  quizkb::KeyboardState s;
  std::string t;
  CHECK(quizkb::applyKey(s, t, quizkb::kKeyAccents, 64) == quizkb::KeyResult::Relayout);
  CHECK(s.page == quizkb::Page::Accents);
  const auto& layout = quizkb::layoutFor(s);
  int letters = 0;
  for (int r = 0; r < layout.rowCount; ++r)
    for (int k = 0; k < layout.rows[r].count; ++k)
      if (fui::keyboardOutputFor(layout, layout.rows[r].keys[k].value)) ++letters;
  CHECK(letters == 25 + 1);  // 25 accents + space
  CHECK(quizkb::applyKey(s, t, 2000, 64) == quizkb::KeyResult::Edited);
  CHECK_EQ_STR(t, "é");
  CHECK(quizkb::applyKey(s, t, fui::QWERTY_KEY_BACKSPACE, 64) == quizkb::KeyResult::Edited && t.empty());
  CHECK(quizkb::applyKey(s, t, quizkb::kKeyAccents, 64) == quizkb::KeyResult::Relayout && s.page == quizkb::Page::Letters);
}
```

- [ ] **Step 2: Run** `host-tests/ui/run.sh` — expected: compile errors.
- [ ] **Step 3: Implement** `QuizKeyboard`.
- [ ] **Step 4: Run** `host-tests/ui/run.sh` — expected: pass.
- [ ] **Step 5: Glyph check.** In the simulator, open a typed-answer question, switch to the accent page, press shift, and capture both pages; then `grep -c "No glyph for codepoint" qa-artifacts/sim.log` — expected `0`. A non-zero count is a blocker to report to the owner (spec), not something to work around.
- [ ] **Step 6: Commit** `feat(quiz): accent page keyboard for Dutch and French`

---

### Task 6: Screens

**Files:**
- Modify: `src/apps_local/quiz/QuizScreens.h/.cpp`, `host-tests/ui/run.sh`, `host-tests/ui/test_ui.cpp`

**Interfaces:**
- Produces, in `quizui` (each `void build*(toybox::Screen&, const <Model>&)`), with `constexpr int kRowsMax = 12;` bounding one page of rows:
  - `DeckListModel { struct Row { const char* name; int learned; int total; bool countsKnown; } rows[kRowsMax]; int rowCount; int page; int pageCount; }` → `buildDeckList`. Actions: `ActionOpenDeck` (value = absolute row), `ActionNewDeck`, `ActionPage` (value = page).
  - `DeckModel { const char* name; int learned; int total; bool hasProgress; bool complete; bool readOnly; int answered; int right; }` → `buildDeck`. Actions: `ActionStudy`, `ActionRestart`, `ActionCards`, `ActionRename`, `ActionDeleteDeck`.
  - `CardListModel { const char* title; struct Row { const char* term; const char* definition; } rows[kRowsMax]; int rowCount; int firstIndex; int page; int pageCount; bool readOnly; }` → `buildCardList`. Actions: `ActionOpenCard` (value = absolute index), `ActionAddCard`, `ActionPage`.
  - `EditorModel { bool isNew; const char* term; const char* definition; int focus /*0 term,1 definition*/; bool termMissing; bool definitionMissing; int16_t keyboardTop; }` → `buildEditor`. Actions: `ActionFocusTerm`, `ActionFocusDefinition`, `ActionSave`, `ActionDeleteCard`.
  - `NameModel { const char* title /*NEW DECK|RENAME*/; const char* name; const char* error; int16_t keyboardTop; }` → `buildName`. Action: `ActionFocusName` (no-op focus).
  - `ConfirmModel { const char* question; const char* confirmLabel; }` → `buildConfirm`. Actions: `ActionConfirm`, `ActionCancel`.
  - Study (v1 `QuizModel`): add `bool showSpelling` (written answer accepted via accent folding: show `model.answer` under CORRECT) and `const char* doneLabel` (`BACK TO DECK`).
  - `int rowsPerPage(int bodyHeight, int rowHeight);` shared by the activity for paging.

- [ ] **Step 1: Variants for the two open shapes.** Build the deck list and the card editor three ways each behind `-DQUIZ_VARIANT=1..3`, render each via `sim-shot.sh` with a seeded card (3+ decks, one long Dutch definition), compose with `tools_local/compose_shots.py`, show the owner, keep the chosen one, delete the macro.
- [ ] **Step 2: Write UI tests** in `test_ui.cpp` following the `--- PLAYER ---` block's pattern (`Rendered`, `toybox::Frame`, `toybox::Screen`): for each builder, build a representative model and assert (a) `!out.interactions.overflowed()`, (b) each listed action is registered exactly once (deck screen: `ActionStudy` absent when `total == 0`, `ActionRestart` present only when `complete`; card list: `ActionAddCard` absent when `readOnly`; editor: `ActionDeleteCard` absent when `isNew`), (c) no drawn rect crosses `keyboardTop` when it is non-zero.
- [ ] **Step 3: Run** `host-tests/ui/run.sh` — expected: fail (builders missing).
- [ ] **Step 4: Implement** the builders with the exact copy from Global Constraints.
- [ ] **Step 5: Run** `host-tests/ui/run.sh` — expected: pass.
- [ ] **Step 6: Commit** `feat(quiz): deck, card list, editor and name screens`

---

### Task 7: Activity — decks, study with progress, rename and delete

**Files:**
- Modify: `src/apps_local/quiz/QuizActivity.h/.cpp`

**Interfaces:**
- Consumes: everything above.
- Produces: `enum class View : uint8_t { DeckList, Deck, Study, Cards, Editor, Name, Confirm };` and one `render`/`route` branch per view. State held: `std::vector<std::string> decks`; `std::string deckName`; `quizstore::LoadedDeck deck`; `std::vector<int> studyCards`; `std::vector<uint64_t> prints`; `quiz::Session session`; `bool answered`; page indices per list; `quizkb::KeyboardState kb`; editor/name buffers and their originals (for "changed?"); `View confirmReturn` plus a pending-confirm action enum.

- [ ] **Step 1: Implement navigation** DeckList → Deck → Study/Name/Confirm and Back up one level (DeckList → `shelf::leave`). Deck list counts are computed for the visible page only (`loadDeck` + `loadProgress` + `learnedCount`), cached until the list is re-entered.
- [ ] **Step 2: Implement study persistence.** Entering Study: `uniqueCards`, `prints`, `loadProgress`, `session.restore`. Save (`snapshot(prints, answered)` → `saveProgress`) on NEXT, on leaving Study, in `onExit()`, and in `prepareForSleep()`. RESTART → `deleteProgress` and a fresh restore. Typed answers use `quizkb` (accents) and set `showSpelling` from `accentsDiffer`.
- [ ] **Step 2b: Implement wake return** (the spec's acceptable fallback: the open deck's screen). `prepareForSleep()` also writes the open deck's name to `/quiz/.progress/resume` (via `quizstore::setResumeDeck(name)`; add it and `std::string takeResumeDeck()` — reads and deletes the file — to `QuizStore`). `onEnter()` calls `takeResumeDeck()`; a non-empty name that is still in `listDecks()` opens that deck's screen instead of the deck list.
- [ ] **Step 3: Implement NEW DECK / RENAME** on the Name view with `validateDeckName` and `nameErrorText`; RENAME pre-fills; Back with a changed name → Confirm `DISCARD CHANGES?`. Read-only decks: RENAME and DELETE DECK hidden (DeckModel.readOnly), and the store's write functions are never called for them — add `if (deck.readOnly) { LOG_ERR(...); return; }` at the top of every write path as the backstop.
- [ ] **Step 4: Implement DELETE DECK** → Confirm `DELETE <NAME>? <n> CARDS` → `deleteDeck` → DeckList.
- [ ] **Step 5: Build and drive the simulator** (`sim-shot.sh`, fresh `fs_agent/quiz/`): open Quiz → Capitals → STUDY → answer one question → Back → Back → reopen Capitals: expected `CONTINUE` and `1 OF 8 LEARNED` only after a written answer, and the deck list row shows the same count. NEW DECK `Dutch` → deck screen shows `NO CARDS YET`. RENAME to `capitals` → `NAME TAKEN`. DELETE DECK `Dutch` → gone from the list. Read-only: seed `Big.tsv` (1001 lines) → deck screen shows `CAN'T EDIT`, no RENAME/DELETE, file unchanged after visiting (`cmp` before/after).
- [ ] **Step 6: Commit** `feat(quiz): deck list, saved progress, rename and delete`

---

### Task 8: Activity — card list and editor

**Files:**
- Modify: `src/apps_local/quiz/QuizActivity.h/.cpp`

**Interfaces:**
- Consumes: Task 7's state and views; `saveDeck`, `kMaxTermBytes`, `kMaxDefinitionBytes`.

- [ ] **Step 1: Implement CARDS** (paged list, tap → Editor on that card, ADD CARD → empty Editor; hidden for read-only decks).
- [ ] **Step 2: Implement the Editor**: focus by tapping a field; GO on TERM moves to DEFINITION, GO on DEFINITION = SAVE; SAVE with an empty (whitespace-only) side marks it `REQUIRED` and stays; save replaces in place or appends, calls `saveDeck`, then rebuilds `prints` and saves progress so it stays in step; DELETE → Confirm `DELETE THIS CARD?`; Back with changes → Confirm `DISCARD CHANGES?`; after SAVE/DELETE return to the card list on the card's page (last page after an add). `preventAutoSleep()` returns true while the editor or name field has unsaved changes.
- [ ] **Step 3: Build and drive the simulator**: in a new deck `Dutch`, add `één` / `one` typed through the accent page, add `huis` / `house`, STUDY, type `een` on the written question → `CORRECT` with `één` shown beneath. Edit `huis` after it is learned → learned count drops by one, `huis` returns as multiple choice. Delete a card; Back out of an edited-but-unsaved card → `DISCARD CHANGES?`. Check `fs_agent/quiz/Dutch.tsv` contains `één\tone` and no `.tmp` files remain.
- [ ] **Step 4: Commit** `feat(quiz): on-device card editing`

---

### Task 9: Device check and wrap-up

**Files:** none new (docs only if something changed).

- [ ] **Step 1: Run** `host-tests/quiz/run.sh` and `host-tests/ui/run.sh` — expected: both pass.
- [ ] **Step 2: Build** `pio run -e sticky` — expected: success. Flash with `pio run -e sticky -t upload --upload-port /dev/ttyACM0` (port access needs the owner's `setfacl`, as before).
- [ ] **Step 3: On the Sticky** (serial bridge `tools_local/device/drive.py` or by hand): create a deck, add a card with `é`, study one question, reboot mid-session, reopen → resumes; confirm boot log has no `No glyph for codepoint`.
- [ ] **Step 4: Update** `docs/apps/` with a `quiz.md` page (deck format, progress file, controls) and commit `docs(quiz): v2 behaviour`.
