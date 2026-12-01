# LEARN v3 Stage 1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn QUIZ into LEARN: per-deck Knowt-style settings, four question types, 15/7 mastery with take-away misses, rounds with a recap, streaks, a finish screen, and text that sizes to fit.

**Architecture:** Same three-way split as v2. `LearnCore` (freestanding rules: settings, mastery, the round engine, grading), `LearnScreens` (freestanding layout over models, with a font-ladder fitting helper), `LearnKeyboard` (unchanged pages), `LearnStore` (all SD I/O: decks, progress v2 JSON, settings JSON, `/quiz`→`/learn`), `LearnActivity` (hardware: input, render, state machine).

**Tech Stack:** C++17/20, FreeInkUI via Toybox, ArduinoJson v7, PlatformIO (`sticky`, `simulator_x4_pro`), host tests (`host-tests/learn`, `host-tests/ui`).

**Spec:** `docs/superpowers/specs/2026-12-01-learn-v3-design.md` (builds on `2026-11-29-quiz-v2-decks-design.md`).

## Global Constraints

- American English in code, comments, docs and UI copy.
- Shelf label `LEARN`; screen header titles say `LEARN`.
- Folder `/learn`; decks `/learn/<name>.tsv`; progress `/learn/.progress/<name>.json` (`"v":2`); settings `/learn/.settings/<name>.json`; resume `/learn/.progress/resume`.
- Limits unchanged: 1000 cards, 512 KB per deck, term 64 B, definition 200 B, name 32 B.
- Goals 1–30 (defaults MC 15, written 7); round lengths {5, 7, 10, 20} (default 7).
- Every SD write: `.tmp` then `replaceFile`. Never write a read-only deck.
- No bare `new`; `.reserve()` before push_back loops; `RenderLock` around every loop-side mutation of what render reads.
- No commits unless the owner asks (owner's global rule); the executor keeps a ledger instead.

## Review Focus

1. A v1 progress file with learned cards, opened by v3, keeps every card learned and keeps them learned if the written goal is later raised.
2. A deck with one card, or with every answer identical, never hangs or offers an empty multiple-choice/true-false question.
3. Resuming after sleep in the middle of a round asks exactly the remaining questions, with the same types and directions.
4. A 200-byte definition as an MC option or prompt is fully readable (wrapped, smaller cut), never cut mid-character.
5. `/quiz` → `/learn` with existing decks and progress: nothing lost, nothing seeded over it.

---

### Task 1: Rename QUIZ to LEARN and move the folder

**Files:**
- Move: `src/apps_local/quiz/*` → `src/apps_local/learn/Learn{Core,Store,Keyboard,Screens,Activity}.{h,cpp}`; namespaces `quiz`→`learn`, `quizstore`→`learnstore`, `quizkb`→`learnkb`, `quizui`→`learnui`; class `QuizActivity`→`LearnActivity`; log tag `"LEARN"`.
- Move: `host-tests/quiz/` → `host-tests/learn/` (`run.sh`, `test_learn.cpp`).
- Modify: `host-tests/ui/run.sh` (paths), `host-tests/ui/test_ui.cpp` (`quiztest`→`learntest`, namespaces), `src/apps_local/Shelf.cpp` (include + `{"LEARN", &icon_learn_32, &LearnActivity::create}`), `tools_local/toybox/icons.txt` (`learn = graduation-cap` with a note), `src/apps_local/ui/ToyboxIcons.h` (splice `icon_learn_32` generated to a scratch file per the manifest warning), `docs/apps/quiz.md` → `docs/apps/learn.md`.
- Modify: `LearnStore.cpp` paths to `/learn`; `LearnCore.h/.cpp` add `FolderPlan`.

**Interfaces:**
- Produces: `enum class FolderPlan : uint8_t { UseLearn, MoveQuiz, Seed };`
  `FolderPlan planFolder(bool learnExists, bool quizExists);`
  `bool showOldDecksNotice(bool learnExisted, bool quizHasDecks);` (in `LearnCore`)
- `learnstore::listDecks()` keeps its signature; adds `bool learnstore::oldDecksLeft();` (true when `/learn` existed before this boot's move and `/quiz` still holds a `.tsv`).

- [ ] Step 1: Move and rename files and symbols (git mv), header titles `"QUIZ"`→`"LEARN"`. Run `host-tests/learn/run.sh` and `host-tests/ui/run.sh`. Expected: both pass with the same check counts as before the move (2650 / 102555).
- [ ] Step 2: Write failing tests in `test_learn.cpp`: `testFolderPlan` — `planFolder(true,true)==UseLearn`, `planFolder(true,false)==UseLearn`, `planFolder(false,true)==MoveQuiz`, `planFolder(false,false)==Seed`; `showOldDecksNotice(true,true)`, `!showOldDecksNotice(false,true)`, `!showOldDecksNotice(true,false)`. Run: fails to compile (no `planFolder`).
- [ ] Step 3: Implement both in `LearnCore.cpp`; in `listDecks()`: `MoveQuiz` renames `/quiz`→`/learn` (on failure LOG_ERR and return an empty list with `folderError()` true); `Seed` creates folders and writes Capitals; `UseLearn` never touches `/quiz`. Run: passes.
- [ ] Step 4: Icon: add `learn = graduation-cap` to `icons.txt`, run `tools_local/toybox/gen_toybox_icons.sh` into a scratch output, splice only `icon_learn_32` into `ToyboxIcons.h`. Build `simulator_x4_pro`. Expected: EXIT 0.

### Task 2: Settings and grading modes

**Files:** Modify `LearnCore.h/.cpp`, `test_learn.cpp`.

**Interfaces (Produces):**
```cpp
enum class QType : uint8_t { Choice, Written, TrueFalse, Flip };
enum class AnswerWith : uint8_t { Term, Definition, Both };
constexpr uint8_t kRoundLengths[] = {5, 7, 10, 20};
constexpr uint8_t kMinGoal = 1, kMaxGoal = 30;
struct Settings {
  bool types[4] = {true, true, false, false};  // indexed by QType
  AnswerWith answerWith = AnswerWith::Term;
  uint8_t roundLength = 7;
  bool shuffle = true, smartGrading = true, retype = false, allowOverride = true;
  uint8_t mcGoal = 15, writtenGoal = 7;
};
bool setType(Settings& s, QType t, bool on);   // false, unchanged, if it would leave none
Settings sanitized(Settings s);                 // clamp goals, snap round length, ensure a type
uint8_t nextRoundLength(uint8_t current);       // 5→7→10→20→5
bool strictMatch(const std::string& typed, const std::string& expected);
bool gradeTyped(const std::string& typed, const std::string& expected, bool smart);
```
JSON lives in `LearnStore` (Task 7); these are its inputs/outputs.

- [ ] Step 1: Failing tests: `testSettingsDefaults` (defaults exactly as above); `testLastTypeCannotBeTurnedOff` (only Flip on → `setType(s, Flip, false)==false` and Flip still on); `testSanitized` (goal 0→1, 99→30, roundLength 6→7, all types off→Choice+Written); `testRoundLengthCycles` (5→7→10→20→5); `testStrictGrading` (`strictMatch("Één","één")`, `strictMatch("de  hond","de hond")`, `!strictMatch("een","één")`, `!strictMatch("cest","c'est")`); `testGradeTypedSmart` (`gradeTyped("een","één",true)`, `!gradeTyped("een","één",false)`).
- [ ] Step 2: Run `host-tests/learn/run.sh`. Expected: compile failure on the missing names.
- [ ] Step 3: Implement. `strictMatch`: NFC both, lowercase ASCII and the accented capitals (reuse the case fold `nameKey` uses), collapse whitespace runs, trim; otherwise byte-equal.
- [ ] Step 4: Run. Expected: PASS.

### Task 3: Mastery counts

**Files:** Modify `LearnCore.h/.cpp`, `test_learn.cpp`.

**Interfaces (Produces):**
```cpp
struct CardState { uint8_t mc = 0, written = 0; bool learned = false; };
bool isRecognition(QType t);   // Choice, TrueFalse, Flip
void applyAnswer(CardState& c, QType t, bool correct, const Settings& s);  // ±1 on the asked kind, floor 0, cap 255; learned latches
void applyOverride(CardState& c, const Settings& s);  // a wrong written answer judged right: +2 written (undo −1, add +1), latch
void relearn(CardState& c, const Settings& s);        // latch learned if counts meet goals (after a goal is lowered)
```
- [ ] Step 1: Failing tests: `testCorrectChoiceAddsToMc` (TrueFalse and Flip too); `testWrongTakesOneAwayFloorZero` (written 0, wrong → 0; written 3, wrong → 2); `testLearnedAtGoal` (14 mc + 1 correct choice → learned; 6 written + 1 → learned); `testLearnedStaysWhenGoalRaised` (learned at 7, then `writtenGoal=10`, `relearn` → still learned); `testLoweringGoalLearns` (mc 5, `mcGoal=5`, `relearn` → learned); `testOverrideNetsPlusOne` (written 3, wrong → 2, override → 4... i.e. state equals a correct answer from 3 → 4).
- [ ] Step 2: Run. Expected: compile failure.
- [ ] Step 3: Implement.
- [ ] Step 4: Run. Expected: PASS.

### Task 4: The round engine

**Files:** Modify `LearnCore.h/.cpp` (replace `Mode`, `Question`, `Progress`, `Session`, `learnedCount`), `test_learn.cpp` (replace the session tests).

**Interfaces (Produces):**
```cpp
enum class Direction : uint8_t { AnswerTerm, AnswerDefinition };
struct Question {
  int card = -1; QType type = QType::Choice; Direction dir = Direction::AnswerTerm;
  int options[kChoices] = {-1,-1,-1,-1}; int optionCount = 0; int correctOption = -1;  // Choice
  int candidate = -1; bool candidateTrue = false;                                       // TrueFalse
};
struct Pending { uint64_t print; QType type; Direction dir; };
struct Progress {
  std::vector<std::pair<uint64_t, CardState>> cards;
  int roundNumber = 0; std::vector<uint64_t> roundCards, roundMissed, roundLearned; std::vector<Pending> left;
  int rounds = 0, answered = 0, right = 0, streak = 0, bestStreak = 0; uint32_t cursor = 0;
};
Progress migrateV1(const std::vector<uint64_t>& learned, int answered, int right, const Settings& s);
int learnedCount(const std::vector<uint64_t>& prints, const Progress& p, const Settings& s);
QType chooseType(const Settings& s, const CardState& c, bool canPair, uint32_t rnd);  // canPair: ≥2 distinct answers
Direction chooseDirection(AnswerWith a, uint32_t rnd);
enum class Phase : uint8_t { Asking, RoundDone, DeckDone };
struct RoundSummary { int number = 0; int size = 0; int firstTry = 0; std::vector<int> cards; std::vector<bool> learnedNow; };
class Study {
 public:
  // cards[i] is study card i (unique by fingerprint), prints[i] its fingerprint.
  void restore(const std::vector<Card>& cards, const std::vector<uint64_t>& prints, const Progress& saved,
               const Settings& s, uint32_t seed);
  Phase phase() const; const Question& current() const;
  void grade(bool correct);   // once per question
  bool canOverride() const;   // last graded was a wrong Written and override allowed
  void overrideLast();
  void next();                // after the verdict; may move to RoundDone / DeckDone
  void startNextRound();      // from RoundDone
  Progress snapshot() const;  // state after the last grade: a resumed study asks what is left
  RoundSummary summary() const;
  const CardState& state(int card) const;
  int learned() const; int total() const; int streak() const; int bestStreak() const;
  int roundPosition() const; int roundSize() const; int roundNumber() const;
  int answered() const; int right() const; int rounds() const;
  const std::string& answerOf(int card, Direction d) const;  // the side being asked for
  const std::string& promptOf(int card, Direction d) const;
};
```
Rules (from the spec, sections 3–5): round = up to `roundLength` unlearned cards taken from `cursor` in deck order or a seeded shuffle of it, wrapping; each asked once; a miss re-inserts the card at `min(pos+3, end)` (at least two questions later); a card learned mid-round drops its remaining entries; the round ends when `left` is empty; `DeckDone` when every card is learned. Type choice: written-only or no recognition types → Written; written off → random recognition; both → recognition while `mc < 3`, then Written on odd `rnd`, else recognition. Choice/TrueFalse need ≥2 distinct answer texts (compared with `foldKeepingAccents`), else fall back to another enabled type, else Flip. TrueFalse: candidate is the true answer on even `rnd`, otherwise another card whose answer text differs.

- [ ] Step 1: Failing tests:
  - `testRoundTakesRoundLengthUnlearned` (10 cards, roundLength 7 → `roundSize()==7`; learned cards skipped).
  - `testMissComesBackLaterInRound` (miss the first question → that card appears again, not as the very next question, and the round doesn't end until it's right).
  - `testRoundDoneThenNextRoundStartsAfterCursor` (cards of round 2 begin after round 1's).
  - `testLearnedMidRoundLeaves` (mcGoal 1: one right answer → card leaves the round).
  - `testDeckDoneWhenAllLearned`.
  - `testStreakAndBest` (3 right → streak 3; a miss → 0, best stays 3; override restores the streak).
  - `testChooseTypeRules` (each settings combination listed above; `mc<3` gives recognition; written-only gives Written; Flip-only gives Flip).
  - `testOneCardDeckNeverOffersChoice` (1 card, Choice+TrueFalse enabled → Flip).
  - `testIdenticalAnswersFallBack` (two cards with the same term → no Choice/TrueFalse).
  - `testTrueFalseCandidateDiffersWhenFalse`.
  - `testDirectionBothUsesBoth` (over 50 seeds both directions occur).
  - `testSnapshotResumesSameQuestions` (grade 2 answers, snapshot, restore into a new `Study` → same `current()` card/type/dir and same remaining sequence).
  - `testEditedCardDropsOut` (restore with a print missing from `prints` → its entries vanish; a new print joins later rounds with counts 0).
  - `testMigrateV1KeepsLearned` (learned prints → `learned=true`, `written=7`; answered/right carried; raising the goal keeps them learned).
- [ ] Step 2: Run. Expected: compile failure.
- [ ] Step 3: Implement `Study` with an xorshift RNG seeded from `seed` (as v2) and every random choice drawn in a fixed order so a snapshot + restore reproduces it (store type and direction in `left`, not re-roll).
- [ ] Step 4: Run. Expected: PASS, and the full `host-tests/learn/run.sh` green.

### Task 5: Text that fits

**Files:** Modify `LearnScreens.h/.cpp`; `host-tests/ui/test_ui.cpp`.

**Interfaces (Produces):**
```cpp
// Binds the BODY slot to a real font id; the activity passes GfxRendererTarget::setFont.
struct FontBinder { void* ctx = nullptr; void (*bind)(void* ctx, int gfxFontId) = nullptr; };
struct FitLadder { const int* fonts = nullptr; int count = 0; int restore = 0; FontBinder binder; };  // largest first
// Draws `text` in `box` with the largest rung that holds all of it wrapped; returns the rung index used.
int fitText(fui::DrawTarget& t, const FitLadder& ladder, fui::Rect box, const char* text, fui::TextAlign align);
// The largest rung at which every one of `texts` fits `width` in at most `maxLines` lines; count-1 if none.
int fitAll(fui::DrawTarget& t, const FitLadder& ladder, const char* const* texts, int n, int16_t width, int maxLines);
```
The activity's ladder: `kLargeFontId, kDisplayFontId, kUiFontId, kReadingFontId, kReadingSmallFontId`, minus any cut that lacks the accent page's glyphs (checked in Step 4). "Fits" means the wrap laid out the whole string within `box.height / lineHeight` lines (the same whole-string test `fittedTitle` uses). At the last rung, overflow ends in an ellipsis at a word or character boundary (never inside a UTF-8 sequence). The BODY slot is restored to `ladder.restore` after drawing.

- [ ] Step 1: Failing tests (FakeTarget with a binder that sets `fontLines`/`fontWidths` for BODY per fake id): `fitPicksTheLargestThatHoldsIt` (short word → rung 0; 200-char text → a later rung, all text in the recorded runs); `fitEllipsizesOnlyAtTheSmallest`; `fitRestoresTheBodySlot`; `fitAllUsesOneSizeForEveryOption`.
- [ ] Step 2: Run `host-tests/ui/run.sh`. Expected: compile failure.
- [ ] Step 3: Implement.
- [ ] Step 4: Glyph check: for each ladder cut, confirm its generated font header covers é è ê ë à ç ï ö ü ô â ä á î í ì ó ò û ù ú ÿ œ æ ñ and capitals; record the result and drop failing cuts from the ladder (ledger a ruling).
- [ ] Step 5: Run. Expected: PASS.

### Task 6: Study screens

**Files:** Modify `LearnScreens.h/.cpp`; `host-tests/ui/test_ui.cpp`.

**Interfaces (Produces):** `ActionId`s added: `ActionTrue=630, ActionFalse=631, ActionFlip=632, ActionGotIt=633, ActionStillLearning=634, ActionOverride=635, ActionNextRound=636, ActionSettings=640, ActionSetting=641, ActionGoalStep=642`.
```cpp
enum class View : uint8_t { Choice, Written, TrueFalse, Flip, Recap, Finish };
struct StudyModel {
  View view; const char* prompt; const char* options[kChoices]; int optionCount, correctOption, chosen;
  const char* candidate; bool candidateTrue; bool flipped;
  bool answered, correct, showSpelling, retyping, canOverride; const char* typed; const char* answer;
  int learned, total, roundPos, roundSize, roundNumber, streak; bool streakMilestone;
  struct RecapRow { const char* text; int mc, mcGoal, written, writtenGoal; bool learnedNow; };
  RecapRow recap[20]; int recapCount; int firstTry;
  int answeredCount, right, rounds, bestStreak; int16_t keyboardTop;
};
void buildStudy(toybox::Screen& screen, const StudyModel& model, const FitLadder& ladder);
```
Layout rules: header "LEARN"; progress line "ROUND n · q OF k" with the deck bar and "STREAK s" right-aligned once s ≥ 3; verdict line "STREAK 10!" at milestones. Choice options are framed boxes (hit-tested with `screen.frame().hit`), sized by `fitAll` (≤3 lines), answered state as v2 (right one solid/inverted, wrong-chosen heavy outline). Written: answer field wraps ≤3 lines showing the tail; after a miss with override allowed an `I WAS RIGHT` button beside `NEXT`; while `retyping`, label "TYPE IT CORRECTLY" and the keyboard stays. TrueFalse: candidate under the prompt, TRUE/FALSE pair. Flip: prompt card is tappable (`ActionFlip`) with a FLIP button; flipped shows the answer under a rule and GOT IT / STILL LEARNING. Recap: "ROUND n", "x OF k RIGHT FIRST TRY", rows with "mc/goal · w/goal" or "LEARNED!", deck bar, NEXT ROUND / DONE. Finish: "DECK LEARNED" in the title slot, stats lines, a static drawn burst (lines radiating around the headline), RESTART / DONE.

- [ ] Step 1: Failing tests: `choiceWrapsLongOptionsAndAllTappable` (4 × 150-char options: 4 hit rects, none overlapping, all inside body, all text recorded); `writtenOffersOverrideAfterAMiss`; `writtenRetypeKeepsTheKeyboard`; `trueFalseOffersBothAndShowsTheAnswerWhenFalse`; `flipShowsAnswerOnlyWhenFlipped`; `recapListsTheRoundWithCounts`; `finishCelebratesAndOffersRestart`; `streakShowsFromThree`.
- [ ] Step 2: Run. Expected: compile failure.
- [ ] Step 3: Implement.
- [ ] Step 4: Run. Expected: PASS.

### Task 7: Deck, settings and card-list screens; storage of settings and progress v2

**Files:** Modify `LearnScreens.h/.cpp`, `LearnStore.h/.cpp`, `test_ui.cpp`.

**Interfaces (Produces):**
```cpp
// LearnScreens
enum class SettingId : uint8_t { Choice, Written, TrueFalse, Flip, AnswerWith, RoundLength, Shuffle, Smart, Retype, Override };
struct SettingsModel { learn::Settings settings; bool refused = false; int page = 0; };
void buildSettings(toybox::Screen& screen, const SettingsModel& model);  // ActionSetting(value=SettingId), ActionGoalStep(value: 0 mc−,1 mc+,2 w−,3 w+)
// DeckModel gains: bool oldDecksNotice (deck list), settings button on the deck page.
// CardListModel::Row gains: const char* progress ("9/15 · 3/7" or "LEARNED").
// LearnStore
bool loadSettings(const std::string& deck, learn::Settings& out);   // false → defaults in out
bool saveSettings(const std::string& deck, const learn::Settings& s);
bool loadProgress(const std::string& deck, const learn::Settings& s, learn::Progress& out);  // reads v2, migrates v1
bool saveProgress(const std::string& deck, const learn::Progress& p);                       // writes v2
// renameDeck / deleteDeck also move / remove /learn/.settings/<name>.json
```
Settings JSON keys: `{"v":1,"types":["c","w","t","f"],"answer":"t|d|b","round":7,"shuffle":true,"smart":true,"retype":false,"override":true,"mcGoal":15,"writtenGoal":7}`, read through `sanitized()`. Progress v2 exactly as the spec's section 8 (`learned` as the third array element; `left` entries `[hex, "c|w|t|f", "t|d"]`).

- [ ] Step 1: Failing UI tests: `settingsRowsToggleAndCycle` (every SettingId row has one hit rect reporting it; goal steppers report 0–3); `settingsSaysWhyTheLastTypeStays` (refused → "KEEP AT LEAST ONE TYPE"); `deckPageOffersSettings`; `cardListShowsCounts`; `deckListShowsOldDecksNotice`.
- [ ] Step 2: Run. Expected: compile failure.
- [ ] Step 3: Implement screens and store functions.
- [ ] Step 4: Run `host-tests/ui/run.sh`. Expected: PASS.

### Task 8: Wire up LearnActivity

**Files:** Modify `LearnActivity.h/.cpp`.

**Interfaces (Consumes):** everything above. Views: `DeckList, Deck, Settings, Study, Cards, Editor, Name, Confirm`.

Behavior: open deck loads settings + progress (migrating v1, then saving v2 on the next save); STUDY/CONTINUE restores `Study`; choose/TF/flip/written route to `grade`; NEXT → `next()` then save; RoundDone → recap, NEXT ROUND → `startNextRound()`; DeckDone → finish, RESTART deletes progress (keeps settings); retype: after a wrong written with `retype` on, keep the field, clear it, accept only a match before NEXT appears (override offered first); settings changes save immediately and re-run `relearn` over the deck's states; card list shows per-card counts; the study ladder binds BODY through a `FontBinder` over the render's `GfxRendererTarget` (bind = `setFont(FONT_BODY, id)`); Back from Study saves; sleep saves and records resume; home gesture rules from v2 unchanged.

- [ ] Step 1: Implement. Build `simulator_x4_pro`. Expected: EXIT 0, no warnings in Learn files.
- [ ] Step 2: Build `sticky`. Expected: EXIT 0.

### Task 9: Verify, document, ship

**Files:** `docs/apps/learn.md`; the guide artifact (`quiz-decks-guide.html` in the scratchpad, republished to the same URL).

- [ ] Step 1: Simulator with a seeded card holding `/quiz` (a v1 deck with learned cards + progress): open LEARN → decks moved to `/learn`, learned counts intact. Screenshot each question type, a recap, the finish screen (mcGoal 1 on a 3-card deck), the settings screen, and a long-definition MC question with Answer with = Definition.
- [ ] Step 2: Sleep/wake mid-round in the simulator if supported; otherwise Back and reopen → same question.
- [ ] Step 3: Write `docs/apps/learn.md` (format, settings, mastery, rounds, files); update the son's guide (LEARN, `learn` folder, settings, 15/7) and republish.
- [ ] Step 4: Final whole-branch review; fix Critical/Important with a failing test first.
- [ ] Step 5: Flash the Sticky (`pio run -e sticky -t upload`), confirm "Hash of data verified".
