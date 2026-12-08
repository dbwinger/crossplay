# Quiz v2: decks and card editing on the device

Status: design, awaiting approval. Builds on v1 (`src/apps_local/quiz/`,
commit `0ea541c` on `feature/quiz-app`).

## Intent

Quiz v1 is a Knowt-style Learn mode on the CrossPlay shelf: each card is asked
as multiple choice, then as a typed answer, and a miss comes back a few
questions later. It studies one deck, `/quiz/deck.tsv`, which has to be made on
a computer.

v2 lets the owner build and keep their own study sets **on the Sticky itself**:
several named decks, a way to pick one, and adding, editing and deleting cards
with the on-screen keyboard. Each deck remembers how far the owner has got, so
studying resumes where it stopped.

## Goals

- Several named decks, listed when Quiz opens.
- Create, rename and delete decks on the device.
- Add, edit and delete cards on the device, typed on the existing keyboard.
- Per-deck progress that survives leaving the app, sleep and reboot: which
  cards are learned, and the order of the questions still to come.
- Knowt-style completion: when every card is learned the deck shows ALL
  LEARNED and a RESTART button. Nothing comes back on its own.
- Decks stay importable: a Knowt/Quizlet TSV export dropped into `/quiz/` is a
  deck.

## Non-goals

- Spaced repetition (cards coming back after days). Explicitly deferred; the
  Study app's FSRS scheduler (`src/apps_local/study/StudyFsrs.*`) is the
  candidate for a later version.
- Entering cards from a phone or browser. Possible later; not in v2.
- Importing Anki decks (the Study app already does that).
- Images, audio, rich text, or more than two sides per card.

## Anti-goals (failures even if it "works")

- **Losing the owner's cards.** A crash, a power loss mid-save, a corrupt
  progress file or an over-long imported deck must never cost cards. Progress
  may be lost; cards may not.
- **Decks that stop being portable.** A deck file must stay plain
  `term<TAB>definition` text that a computer, Knowt or Quizlet can read.
- **Discarding typed text silently.** Typing on e-ink is slow; leaving an edit
  with unsaved changes must ask first.

## Constraints

- Device: Seeed reTerminal Sticky and Xteink X4 Pro, ESP32-S3, 8MB PSRAM,
  800x480 1-bit e-ink drawn as a 480x800 portrait view, capacitive touch. Every
  repaint is a ~0.3s partial refresh, so each keypress costs one.
- Fork conventions (read before building): `LOCAL_SCOPE.md`, `docs/shelf.md`,
  `docs/building-apps.md`, `docs/design-language.md`. In particular:
  - Three-way split: rules in `QuizCore` (freestanding, host-testable),
    layout in `QuizScreens` (FreeInkUI via Toybox, freestanding), hardware in
    `QuizActivity`.
  - Chrome comes from FreeInkUI (`toybox::Screen`): lists, buttons, popups,
    keyboard. Only the quiz's own surfaces are hand-drawn.
  - Touch-first. Back (left-edge swipe or Back button) goes up one level.
  - Lists that do not fit are paged a screen at a time (vertical swipe, side
    keys, numbered marks), the way `ShelfFolderActivity` does it, not
    scrolled.
  - All SD access through `HalStorage` (`Storage`), never SdFat directly.
  - Fork apps write their UI words as uppercase literals, not `tr()` keys
    (see `PlayerScreen.cpp`, v1 Quiz).
- The keyboard is `toybox::drawSearchKeyboard` (QWERTY, shift, symbols page,
  backspace, GO), extended with an accent page (below). It cannot type a tab
  or a newline, which is what keeps typed cards valid TSV.

## Approaches considered

**A. TSV decks with a progress file beside each (chosen).** Each deck stays a
`term<TAB>definition` file in `/quiz/`. Progress lives in a separate file per
deck in a hidden folder. Each card's progress is keyed by a fingerprint of its
exact text, so editing a card changes its fingerprint and that card resets on
its own, which is the reset rule the owner chose. Decks stay portable and a
broken progress file cannot hurt them. Costs: two files per deck, and every
card edit rewrites the deck file.

**B. One JSON file per deck holding cards and progress.** One file and no
fingerprint matching, but imported TSV decks would need converting, decks stop
being hand-readable, and a damaged file loses the cards along with the
progress. Rejected against the anti-goals.

The owner picked A.

## What the owner decided

- Cards are entered **on the Sticky**, not from a phone.
- The full feature set: **named decks, a deck picker, add/edit/delete cards.**
- Progress is **remembered** per deck.
- Completion is **Knowt-style**: ALL LEARNED plus RESTART; no spaced review.
- Storage is **approach A**.
- Accented letters can be typed on the device, for **Dutch and French**,
  through an **accent page** on the keyboard (see Keyboard below).
  Hold-for-accent was considered and set aside.
- Grading a typed answer **ignores missing or different accents** (see
  Grading below).

## The design

### Files on the card

```
/quiz/
  Spanish.tsv            one deck; its name is the filename without .tsv
  Capitals.tsv
  .progress/
    Spanish.json         progress for Spanish.tsv
```

- **A deck** is any `*.tsv` file directly in `/quiz/`. Its display name is the
  filename without the extension, shown as-is (case preserved). Parsing is
  v1's `quiz::parseDeck`: one card per line, split at the first tab, both
  sides trimmed, lines without a tab or with an empty side skipped.
- **v1's file** `/quiz/deck.tsv` simply becomes a deck named "deck". No
  migration code.
- **First run** (no `*.tsv` in `/quiz/`): Quiz writes v1's sample deck as
  `/quiz/Capitals.tsv` so there is something to study. *Claude's call.* It is
  an ordinary deck the owner can delete.
- **Writing a deck** rewrites the whole file as `term\tdefinition\n` lines, in
  the deck's current card order. Write to `<name>.tsv.tmp`, then replace the
  original, so a power loss mid-write leaves either the old file or the new
  one, never half of one. If `HalStorage` cannot rename over an existing file,
  remove then rename, and on startup treat a leftover `.tmp` as the newer copy
  only if the `.tsv` is missing. *Claude's call; exact calls left to the
  builder.*
- **Lines that are skipped on load** (no tab, empty side) are dropped the next
  time the deck is written. Acceptable: they were never cards.
- **Deck size.** v1 stops parsing at 200 cards and reads at most 32KB
  (`kMaxDeckBytes`). v2 raises the cards cap to 1000 and the read cap to 512KB
  (1000 cards at the 64 + 200 byte limits is about 265KB; cards live in
  PSRAM). `parseDeck` reports whether it stopped at the card cap.
  *Claude's call.*
- **A deck that cannot be loaded whole is read-only.** That covers a deck that
  hit the card cap, a file over the read cap, and a failed read
  (`HalStorage::readFileToString` returns false on oversize, OOM or I/O error,
  never a partial read). Such a deck shows in the list with a "CAN'T EDIT"
  note on its deck screen. It can still be studied when it parsed, but
  nothing ever writes its file: no ADD, edit, delete or rename. It **never**
  falls back to the sample deck or to an empty deck, because the next save
  would then overwrite the owner's cards. A 0-byte file is an empty, editable
  deck (there is nothing to lose). *Claude's call; fixes an anti-goal hole the
  builder check found.*

### Fingerprints and progress

- A card's **fingerprint** is a 64-bit FNV-1a hash of `term + "\t" +
  definition`, exactly as stored (after trimming). Editing either side changes
  it.
- **Exact duplicates are one card for studying.** Cards with identical text
  share a fingerprint, so the study session is built over unique fingerprints:
  a duplicate is asked once, learned once, and counted once in
  `learned/total`. Both lines stay in the file and both show in the card list.
  Cards that share only a term (different definitions) are different cards.
  *Claude's call.*
- **Progress file** `/quiz/.progress/<name>.json`, written with ArduinoJson
  (already a dependency):

  ```json
  {
    "v": 1,
    "learned":  ["9f3a...", "..."],
    "queue":    [["c1d2...", "c"], ["77aa...", "w"]],
    "answered": 14,
    "right":    11
  }
  ```

  - `learned`: fingerprints of cards answered right in writing.
  - `queue`: the questions still to come, in order, each a fingerprint and a
    mode (`c` multiple choice, `w` written). If the owner leaves while a
    question is unanswered, it is at the front, so they come back to the same
    question. If they leave after answering but before NEXT, the save is taken
    as if NEXT had been tapped: the answer counts, its retry or promotion is
    scheduled, and the next question is at the front. No question is ever
    asked twice in a row because of a save. *Claude's call.*
  - `answered` / `right`: the running totals the ALL LEARNED screen shows.
  - Fingerprints are written as 16 hex digits.
- **Resuming** a deck rebuilds the v1 `quiz::Session` from the file:
  1. Drop `learned` and `queue` entries whose fingerprint is no longer in the
     deck (deleted or edited cards).
  2. Every card in the deck that is neither learned nor in the queue (new
     cards, edited cards) is appended to the queue as multiple choice, in deck
     order.
  3. If the queue is empty and every card is learned, the deck is complete.
- **Saving** happens when NEXT is tapped (one small write per question; the
  e-ink refresh for that answer costs more), on RESTART, and in `onExit()`
  and before sleep, using the "as if NEXT" rule above. It also happens after any card edit, add or delete, so the file
  stays in step with the deck.
- **A missing or unreadable progress file** means "start fresh" for that deck.
  It is never an error the owner has to deal with; the bad file is overwritten
  on the next save.
- **RESTART** deletes the progress (all cards back to unlearned, fresh shuffled
  queue, totals zero).
- **Renaming** a deck renames both files. **Deleting** a deck deletes both.

### Changes to the rules (`QuizCore`)

- `Session` gains a way to start from a saved state: a queue of
  `(card index, mode)` items, a learned set, and the two totals. Rebuilding
  from fingerprints to indices happens in a new freestanding helper, so it can
  be host-tested.
- `Session` exposes its remaining queue and learned set so the activity can
  save them.
- New freestanding helpers: `fingerprint(card)`, `serializeDeck(cards)`, deck
  name validation (below), and progress to/from JSON if the JSON layer can be
  kept freestanding; otherwise in the activity.
- v1's scheduling rules (promote after a right choice, retry gap 3, promote gap
  5) are unchanged.

### Screens

All screens use the Toybox chrome v1 uses (`QUIZ`-style header band). Back
always goes up one level; from the deck list it leaves to the shelf
(`shelf::leave`).

**1. Deck list** (what QUIZ opens to)

```
QUIZ
──────────────────────
Spanish          12/42 >
Capitals          8/8  >
Bio 101           0/17 >
        (1)(2)
[ NEW DECK ]
```

- One row per deck, sorted by name (case-insensitive). The right-hand value is
  `learned/total`.
- Paged like the shelf when there are more rows than fit. Only the visible
  page's counts are computed (its decks and progress files read when the page
  is shown), so opening the list costs one page of reads, not every deck.
  Up to 200 decks (`HalStorage::listFiles`' limit). *Claude's call.*
- NEW DECK opens the name screen; on save, the new (empty) deck's screen opens.

**2. Deck screen**

```
SPANISH
──────────────────────
12 OF 42 LEARNED
[=====-----------------]

[ CONTINUE ]      (STUDY when there is no progress yet)
[ CARDS    ]
[ RENAME   ]
[ DELETE DECK ]
```

- CONTINUE when the deck has saved progress, STUDY when it has none. When the
  deck is complete it shows ALL LEARNED with the totals and RESTART instead.
- A deck with no cards shows "NO CARDS YET" and only CARDS / RENAME / DELETE.
  A deck with one card studies in written mode only (v1 already does this).
- DELETE DECK asks first ("DELETE SPANISH? 42 CARDS"), via a FreeInkUI popup.

**3. Study** is v1's choice and written screens, unchanged except: the progress
line counts this deck, Back saves and returns to the deck screen, and the
completion screen's button is BACK TO DECK (RESTART lives on the deck screen).

**4. Card list**

```
SPANISH · 42 CARDS
──────────────────────
el gato
  the cat
la casa
  the house
...
        (1)(2)(3)
[ ADD CARD ]
```

- Each row shows the term, with the definition beneath in the small face,
  truncated to one line. In deck file order (new cards are appended).
- Paged like the shelf.
- Tapping a card opens the card editor on it. ADD CARD opens it empty.
- Read-only (over-cap) decks hide ADD CARD and do not open the editor.

**5. Card editor**

```
EDIT CARD                     (NEW CARD when adding)
──────────────────────
TERM
| el gato_            |
DEFINITION
| the cat             |
[ SAVE ]  [ DELETE ]          (DELETE only when editing)
[ keyboard ............... ]
```

- Two fields. Tapping a field moves the cursor there. The keyboard's GO moves
  from TERM to DEFINITION, and from DEFINITION saves.
- SAVE requires both sides non-empty (whitespace-only counts as empty); with
  either empty, SAVE does nothing and the empty field's label says REQUIRED.
- Limits: term 64 bytes, definition 200 bytes (UTF-8), enforced while typing.
  The definition field wraps to as many lines as the space above the keyboard
  allows.
- Editing an existing card replaces it in place (same position in the deck);
  adding appends.
- DELETE asks first ("DELETE THIS CARD?").
- Back with unsaved changes asks "DISCARD CHANGES?"; Back with none just
  leaves.
- While the editor has unsaved changes the app holds off auto-sleep
  (`Activity::preventAutoSleep()`), so typed text is not lost to the idle
  timer. A deliberate power-off or sleep press still discards the draft.
  *Claude's call.*
- After SAVE or DELETE, back to the card list, on the page that holds the card
  (or the last page after an add).

**6. Name screen** (NEW DECK and RENAME)

```
NEW DECK
──────────────────────
NAME
| Bio 101_            |
[ keyboard ............... ]
```

- One field; GO saves.
- Valid names: 1 to 32 bytes after trimming; none of `/ \ : * ? " < > |`; not
  starting with `.`; not ending with `.` or a space (FAT drops them); not
  equal, with ASCII case folded, to another deck's name. An invalid name keeps
  the screen and says why under the field (NAME TAKEN, NAME CAN'T USE /, ...).
  *Claude's call on the FAT and case-folding details.*
- RENAME starts with the current name filled in. Imported decks whose
  filenames break these rules still open and study; the rules apply only to
  names typed here.
- Back with a changed name asks "DISCARD CHANGES?", like the card editor.

### Keyboard: the accent page

The owner studies Dutch and French. No built-in layout covers both
(`QwertzDe` lacks é/ë, `AzertyFr` lacks ë/ï and puts letters where a QWERTY
hand does not expect them), and Dutch typists use plain QWERTY, so the layout
stays `QwertyEn` and gains a third page shared by both languages.

- A key beside `?123` labelled `ÁÉ` switches to the accent page, the way
  `?123` switches to symbols. On the accent page that key reads `ABC` and
  returns to letters.
- The accent page holds, in lowercase: `é è ê ë à â ä á ï î í ì ô ö ó ò û ù
  ü ú ç ÿ œ æ ñ`, plus the page's own backspace and GO. Shift gives the
  capitals (`Œ Æ Ÿ` included).
  - Dutch needs `é ë è ï ö ü` (and `ó á` for emphasis); French needs `é è ê ë
    à â î ï ô û ù ü ç ÿ œ æ`.
  - The most used across both, `é è ê ë à ç ï ö ü ô`, go on the first row.
    The rest of the arrangement is the builder's.
- `œ`/`Œ` (U+0153/U+0152) and `Ÿ` (U+0178) are outside Latin-1, so font
  coverage for them is checked separately (next bullets).
- Built with the SDK's custom-layout support (`buildKeyboardLayout` /
  caller-owned layout storage in `components/keyboard/keyboard.h`), not by
  forking the keyboard component. Used by every Quiz text field: the card
  editor, the name screen, and typed answers while studying.
- Every key outputs UTF-8. The byte limits (term 64, definition 200, name 32)
  count bytes, and backspace must remove a whole UTF-8 character, not one byte
  (v1's `typed.pop_back()` would split `é`).
- The glyphs must exist in the faces the keyboard and the fields draw with.
  The builder confirms every letter on the page, in both cases, against the
  key-label face and the reading serif, using the `toybox` font coverage
  helper (`ToyboxFonts.h`: the "has a glyph for cp" check). A letter a face
  cannot draw is a blocker to raise, not a key to leave blank.
- *Claude's call:* the accent page is the only accent route in v2. Hold for
  an accent (phone-style) can be added later for `é` alone if it proves worth
  it.

### Grading typed answers

- A typed answer matches when it equals the term after folding case,
  spacing, punctuation **and accents**: `een`, `één` and `èèn` all match
  `één`; `coeur` matches `cœur`. Folding maps every letter on the accent page
  to its base letter, `œ` to `oe`, `æ` to `ae`, and `ß` to `ss`.
- When the match needed accent folding (what was typed differs from the term
  once only case, spacing and punctuation are folded), the verdict is still
  CORRECT, and the term is shown under it with its accents, so the owner sees
  the right spelling.
- Multiple-choice grading is unchanged (by text, v1's fix).

### Navigation summary

```
Shelf ── QUIZ deck list ──┬─ NEW DECK ─ name screen ─> deck screen
                          └─ deck screen ─┬─ STUDY/CONTINUE ─ study
                                          ├─ CARDS ─ card list ─ card editor
                                          ├─ RENAME ─ name screen
                                          └─ DELETE DECK ─ confirm ─> deck list
```

Waking from sleep returns to whichever screen was showing (the shelf already
brings an app back on wake; Quiz needs to restore its own screen inside that).
*Claude's call*: if restoring the exact screen is more than a small amount of
work, landing on the deck screen of the deck that was open is acceptable.

## Verification

- Host tests (`host-tests/quiz/`): fingerprints, deck serialize/parse
  round-trip, name validation, progress JSON round-trip, and resume rules
  (deleted card dropped, edited card back to multiple choice, new card
  appended, complete deck detected). Accent folding (`een`/`één`,
  `coeur`/`cœur`, capitals, `ß`), UTF-8-safe backspace, and byte limits that
  never split a character.
- `host-tests/ui`: a block for each new screen, per the fork's practice.
- Simulator (`scripts_local/sim-shot.sh`): scripted flows for create deck, add
  two cards, study one question, leave, reopen and see CONTINUE resume the
  same question; edit a learned card and see it return unlearned; delete a
  deck.
- Device: one pass on the Sticky through the same flow, plus a reboot in the
  middle of a study session.

## Left to the builder

- Exact layouts, spacing and type sizes, within the fork's design language
  (the three-variant rule for new screens applies).
- Which FreeInkUI components back each screen (list, popup, text field), and
  how focus between the two editor fields is drawn.
- File-replace mechanics on `HalStorage`.
- Whether the JSON layer lives in `QuizCore` or the activity.
- A proper shelf icon for Quiz (v1 borrows Forehead's).
