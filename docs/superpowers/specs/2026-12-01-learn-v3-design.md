# LEARN (Quiz v3): Knowt-style settings, mastery, rounds, keyboard

Status: stage 1 built; stage 2 built (`plans/2026-12-05-learn-v3-stage2-keyboard.md`). Builds on
[`2026-11-29-quiz-v2-decks-design.md`](2026-11-29-quiz-v2-decks-design.md),
whose storage rules (atomic writes, read-only decks, fingerprints) all still
hold unless this document changes them.

## Intent

The QUIZ app is how the owner's son studies Dutch and French on the reTerminal
Sticky. v2 works but is rigid: every card goes multiple choice then written
once and is "learned", answers must fit one line, and text is one size whatever
its length. v3 makes it feel like Knowt's Learn mode on the device: you choose
how you are asked, a card is learned only after real repetition, study comes
in rounds with a recap, text of any length is readable, and (stage 2) a
Bluetooth keyboard can do the typing. The owner's brief ended "make it oh so
awesome", so the round recap, streaks and the finish screen are requirements,
not polish.

## Goals

- The app is called **LEARN** on the shelf.
- Per-deck settings like Knowt's Learn options (list below).
- Four question types: multiple choice, written, true or false, flip cards.
- Mastery by repetition: a card is learned at **15 correct multiple-choice
  answers or 7 correct written answers**; a wrong answer takes one away.
- Rounds of a few cards, each ending in a recap; a streak counter; a finish
  screen when the deck is learned.
- Multiple-choice options can be long (wrap to several lines), and all study
  text takes the largest size that fits.
- Stage 2: type answers, cards and names with a Bluetooth keyboard.

## Non-goals

- Knowt's "starred terms only", exam-date pacing, audio and sound effects.
- Spaced repetition across days (the separate STUDY app does FSRS; LEARN stays
  a drill-until-learned tool).
- Any sync with Knowt or Quizlet; decks still arrive as TSV files.
- Removing or changing the existing STUDY app (Anki/FSRS), which keeps its
  name and shelf row.

## Anti-goals (failure even if it "works")

- Losing a deck or anyone's learned cards in the upgrade.
- Screens that take noticeably longer to draw than v2's, or full-panel
  flashes on every answer.
- Text cut off mid-word or mid-character with no way to read the rest.
- Stage 2 breaking page turning in books, or a radio that keeps the device
  from sleeping.

## Approaches considered

1. **Two stages (chosen by the owner).** Stage 1 is everything inside the
   app; stage 2 is the Bluetooth keyboard, which changes the shared
   `lib/BlePageTurner` module. Stage 1 ships and is used before stage 2's risk
   is taken on.
2. **One release.** Less total work, but nothing reaches the device until the
   hardest piece works.

Within stage 1, the study engine is rebuilt around rounds and per-card counts
rather than extending v2's single queue: v2's queue has no notion of a round
or a count, and bolting both on would leave two models of "learned" side by
side.

---

## Stage 1

### 1. Name, icon, folder

- Shelf entry `{"LEARN", &icon_learn_32, &LearnActivity::create}` replaces the
  QUIZ entry in `kApps` (same position, last).
- Icon: Lucide `graduation-cap`, the owner's pick. `tools_local/toybox/icons.txt`
  records that graduation-cap was rejected for STUDY as too close to the chess
  crown at 32px; that crown is on the Games row and LEARN is on the Apps row,
  so the owner's pick stands. Follow the manifest's warning: regenerate to a
  scratch file and splice the one new icon in by hand.
- Code moves from `src/apps_local/quiz/` to `src/apps_local/learn/` with
  `Quiz*` renamed `Learn*` (and namespaces `quiz`/`quizstore`/`quizkb` to
  `learn`/`learnstore`/`learnkb`), as its own mechanical first commit.
  Host tests move to `host-tests/learn/`. `docs/apps/quiz.md` becomes
  `docs/apps/learn.md`. *(My call: one name everywhere beats a QUIZ codebase
  behind a LEARN label.)*
- **Folder `/quiz` becomes `/learn`.** On entering the app, `listDecks()`:
  - `/learn` exists: use it; never touch `/quiz`.
  - only `/quiz` exists: rename `/quiz` to `/learn` (one directory rename;
    progress under `.progress` moves with it). If the rename fails, show an
    error and use nothing; never copy file by file.
  - neither exists: create `/learn` and seed the sample deck, as v2 did for
    `/quiz`.
  - both exist and `/quiz` still holds `.tsv` files: the deck list shows a
    one-line notice ("OLD DECKS ARE IN THE QUIZ FOLDER") so they don't look
    lost; nothing is merged automatically. *(My call.)*

### 2. Deck settings

A **SETTINGS** button joins the deck page (STUDY, RESTART, CARDS, SETTINGS,
RENAME, DELETE). Settings are per deck, saved in
`/learn/.settings/<name>.json` (a folder of their own, so a deck named
`x.settings` cannot collide). RESTART forgets progress but keeps settings.
Rename and delete move or remove the settings file with the deck. A missing
or unreadable settings file means defaults.

| Setting | Choices | Default |
|---|---|---|
| Question types | any non-empty set of Multiple choice, Written, True or false, Flip cards | Multiple choice + Written |
| Answer with | Term, Definition, Both | Term |
| Round length | 5, 7, 10, 20 | 7 |
| Shuffle | on / off | on |
| Smart grading | on / off | on |
| Re-type wrong answers | on / off | off |
| Override wrong answers | on / off | on |
| Multiple-choice goal | 1–30 | 15 |
| Written goal | 1–30 | 7 |

- **Answer with Term** is v2's behavior: the definition is shown, the term is
  the answer. **Definition** swaps them. **Both** picks a direction at random
  for each question.
- **Smart grading on** is v2's `answersMatch`: case, spacing, punctuation and
  accents ignored, with SPELLED shown when only accents differed. **Off**:
  accents and punctuation must match; case and runs of spaces are still
  ignored. *(My call: on this keyboard, capitals are a chore, not
  knowledge.)*
- **Shuffle off** takes cards into rounds in file order; on, in a random
  order fixed per pass through the deck.
- Turning off the last question type is refused (the toggle doesn't change).
- The settings screen is a list of rows that toggle or cycle on tap, with
  − / + for the two goals. The layout is the builder's; it may take two pages.

### 3. Mastery

Each card (by fingerprint) has two counts, `mc` and `written`, starting at 0.

- A correct **multiple choice**, **true or false**, or **flip "got it"** adds
  1 to `mc`. A correct **written** answer adds 1 to `written`.
- A wrong answer subtracts 1 from the count of the kind that was asked
  (flip "still learning" counts as wrong), never below 0.
- A card is **learned** when `mc >= mcGoal` or `written >= writtenGoal`, and
  once learned it **stays learned** until RESTART or an edit of its text, even
  if a goal is later raised. The progress file stores a learned flag per card
  for this; lowering a goal learns any card that now meets it. Learned cards
  are not asked again until RESTART. *(My call: raising a goal should never
  take away cards someone already finished.)*
- Every wrong answer subtracts, including on a card re-asked within the same
  round: that is the rule the owner chose, and it is what makes 15/7 mean
  something.
- One pair of counts per card serves both directions when Answer with is
  Both. *(My call: separate per-direction counts would double the work to
  learn a deck.)*
- **Override** (written only): after NOT QUITE, an "I WAS RIGHT" button turns
  that answer into a correct one: the −1 is undone and +1 applied, the
  streak is restored, and the round treats it as answered right.
- **Re-type** (written only): after a wrong written answer the field clears
  and the question stays until the correct answer is typed (graded with the
  deck's grading setting). The re-typed answer changes no count. Override,
  if on, is offered before the re-type.
- Editing a card's text makes it a new card with counts 0 (fingerprint rule,
  unchanged from v2).

### 4. Question types and how one is chosen

- **Multiple choice:** the prompt plus up to 4 options: the card's answer and
  others drawn from other cards' answer sides with different text (compared
  with grading off, so `één` and `een` are different options).
- **Written:** as v2, with the re-type and override additions. The typed limit
  is `max(64, answer bytes + 16)`, so a definition can be typed in full. The
  answer field wraps to up to 3 lines, and past that shows the end of what
  was typed (where the cursor is). *(My call.)*
- **True or false:** the prompt and one candidate answer, which is the right
  one half the time and otherwise another card's answer with different text.
  Buttons TRUE / FALSE. After answering, a false pair also shows the right
  answer.
- **Flip:** the prompt alone on the card; tapping the card or FLIP shows the
  answer underneath; then GOT IT / STILL LEARNING.
- Multiple choice and true or false need two different answers in the deck;
  when the deck can't provide them, that question becomes another enabled
  type, or flip if none fits.

**Choosing a type** for each question among the enabled ones:

- Recognition types R = enabled among {multiple choice, true or false, flip}.
- Only written enabled, or R empty: written.
- Written off: a random type from R.
- Both: while the card's `mc` is below 3, a random type from R; after that,
  written half the time and a random type from R otherwise.

*(My call: recognize first, then recall, which is what v2's MC-then-written did
and what the owner described for "both". The builder may tune the threshold.)*

### 5. Rounds

- A round takes up to *round length* unlearned cards, in shuffle or file
  order, starting after the last round's cards so every card gets a turn
  before any repeats.
- Each card in the round is asked once. A miss puts it back into the round,
  at least two questions later (or at the end if fewer remain), until it is
  answered right once in this round. A card that becomes learned mid-round
  leaves the round.
- When every card in the round has been answered right, the **recap** shows.
- The whole round (its cards, what's left, its score) is saved after every
  answer, so Back, leaving the app, and sleep resume mid-round exactly as v2
  resumed mid-session.

### 6. The screens that make it fun

- **Study screen:** the header shows the deck's learned/total bar (as v2) and
  the round's position ("3 of 7"), plus the current streak once it reaches 3.
- **Verdicts:** CORRECT / NOT QUITE as in v2. At every 10th answer in a streak
  the verdict line reads "STREAK 10!" (20, 30, …).
- **Round recap:** title "ROUND n", score "6 of 7 right first try", the round's
  cards each with their counts as two small bars or "9/15 · 3/7", the ones
  learned this round marked LEARNED!, the deck bar, and NEXT ROUND / DONE.
- **Finish screen:** when the last card is learned, a full screen in the large
  display cut, "DECK LEARNED", with rounds played, answers given, accuracy and
  best streak, a static drawn burst (no animation on e-ink), and RESTART /
  DONE. It replaces v2's ALL LEARNED.
- **Card list:** each row's subtitle gains the card's counts or LEARNED.
- The existing partial-refresh behavior is kept; no new full refreshes per
  answer.

### 7. Text that fits

- One layout helper picks, for a box and a string, the **largest cut that
  holds the whole string word-wrapped**, walking a ladder of the existing
  Toybox cuts from large to small (`kLargeFont`, `kDisplayFont`, `kUiFont`,
  the reading cuts). Only when the smallest cut still overflows is the text
  cut, and then at a word or character boundary with an ellipsis, never
  mid-UTF-8 sequence.
- Every cut on the ladder must have the glyphs the accent page types
  (é è ê ë à ç ï ö ü ô â ä á î í ì ó ò û ù ú ÿ œ æ ñ and capitals). The builder
  checks each cut, and drops from the ladder any cut that lacks them.
- Used for: the prompt card, the true-or-false candidate, the flip answer,
  the written answer shown after a miss, and the recap rows.
- **Multiple-choice options:** each option is a tappable framed box (not the
  one-line SDK button) holding up to 3 wrapped lines. All four options use one
  size: the largest at which every option fits. Option boxes take the height
  that size needs; the prompt card gets the rest, with a floor so it never
  shrinks below about a quarter of the body.

### 8. Saved progress, format v2

`/learn/.progress/<name>.json`:

```json
{"v":2,
 "cards":{"<16 hex>":[mc, written, learned], ...},
 "round":{"n":4, "cards":["<hex>",...], "left":[["<hex>","c|w|t|f","t|d"],...],
          "firstTry":5, "asked":9},
 "stats":{"rounds":3, "answered":120, "right":97, "streak":4, "bestStreak":17},
 "cursor":12}
```

- `learned` is 0 or 1. Cards with both counts 0 and not learned may be
  omitted. Counts are clamped to 0–255.
- The v2 limits carry over unchanged: 1000 cards, 512 KB per deck, so the
  counts and a round fit comfortably in RAM.
- `round.left` is the remaining questions in order, with each one's type and
  direction, so a resumed round asks exactly what it would have.
- `cursor` is where the next round starts in the deck's order.
- **Migration from v1** (`"v":1`): each fingerprint in `learned` gets
  `learned` = 1 and `written` = the deck's written goal; the v1 queue is
  dropped; `answered`/`right` carry into `stats`. Written back as v2 on the
  next save. An unreadable file means a fresh start, as in v2.

### 9. Son's guide

The published guide ("Sticky Quiz Decks") is updated for LEARN and the
`learn` folder, plus a short section on settings and the 15/7 rule.

---

## Stage 2: Bluetooth keyboard

### What exists

`lib/BlePageTurner` owns the radio (the SDK's `BleKeyboardHost`, BLE only, one
connection). It starts the radio only in the book reader (and at Home on S3
builds), and turns decoded keys into page actions; "plain typing turns
nothing". Pairing lives in Settings → Bluetooth (`BleSettingsActivity`).

### Scope

Stage 2 gets its own plan, written after stage 1 is on the device and in use.
The implementation plan for this document covers stage 1 only. The SDK
already decodes Enter, Backspace, Tab, Escape, the arrows, Home/End and Page
Up/Down (`SpecialKey` in `BleKeyboardHost.h`), so no SDK change is expected;
the new `Where` value is in-memory scene state and touches no saved JSON.

### What changes

- A new scene, `Where::Typing`, which LEARN reports for as long as it is the
  activity in front. The module may start the radio there under the same heap
  checks it uses for the reader (`RadioPolicy.h`), and stops it on leaving,
  before sleep, and when File Transfer or Wi-Fi is on.
- In `Typing`, decoded keys go to a new host hook that hands the activity in
  front a key event (printable character, Enter, Backspace, Tab, Escape,
  arrows) instead of page actions. Everything the reader does is unchanged.
- LEARN's key handling:
  - Text fields (written answer, card editor, deck name): characters type;
    Backspace erases; Enter is OK; Tab switches term/definition in the editor.
  - Multiple choice: 1–4 pick. True or false: T / F. Flip: Space flips, 1 =
    got it, 2 = still learning. After a verdict, Enter is NEXT.
  - Escape is Back.
- While a keyboard is connected, written questions hide the on-screen
  keyboard (more room for text) and show an "ÁÉ" key that brings back the
  accent page, since the BLE host only delivers plain ASCII.
- Pairing a keyboard uses the existing Bluetooth settings screen; whether it
  needs changes for keyboards (vs. page-turner remotes) is the first thing
  the stage 2 builder establishes.
- `lib/BlePageTurner/test` must still pass, with new tests for the Typing
  scene.

### Risks

- Heap: the reader's radio start already competes with chapter builds; LEARN
  is lighter, but the start must use the same checks.
- One connection: a page-turner remote and a keyboard cannot be connected at
  once; whichever the bonded-reconnect policy picks wins.
- Only BLE keyboards work; Bluetooth Classic keyboards cannot connect.

---

## Testing

- Host tests (`host-tests/learn/`): counts and the take-away rule, learned
  derived from goals, override and re-type, type choice for every settings
  combination, MC/TF fallback on tiny decks, rounds (re-insertion, learned
  mid-round, cursor), v1→v2 migration, settings defaults and refusal of an
  empty type set, smart grading off.
- UI tests (`host-tests/ui/`): the fitting helper (largest cut chosen,
  ellipsis only at the smallest), MC option sizing, each new screen built
  without overlap at 480×800.
- Simulator: every question type, a recap, the finish screen, a long
  definition as an MC option, the `/quiz` → `/learn` move on a card with v2
  decks and progress.
- Device: flash, study a round, sleep and wake mid-round. Stage 2 needs a BLE
  keyboard on hand.

## Left to the builder

- Exact layouts of the settings, recap and finish screens within the Toybox
  design language.
- The burst graphic on the finish screen.
- Whether option boxes reuse a FreeInkUI component or are drawn and
  hit-tested by hand.
- Stage 2's internal shape inside `lib/BlePageTurner`, within the rules above.
