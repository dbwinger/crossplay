# Learn

Knowt-style flashcards on the Apps shelf (it was QUIZ until v3). Decks are
studied in rounds: multiple choice, written, true or false and flip cards,
until every card is learned. Decks are built and edited on the device or
copied on from a computer. The designs and their reasons:
[`2026-11-29-quiz-v2-decks-design.md`](../superpowers/specs/2026-11-29-quiz-v2-decks-design.md)
(decks, storage) and
[`2026-12-01-learn-v3-design.md`](../superpowers/specs/2026-12-01-learn-v3-design.md)
(settings, mastery, rounds).

## On the card

```
/learn/<name>.tsv              one deck; the name is the filename
/learn/.progress/<name>.json   that deck's saved place ("v":2)
/learn/.progress/resume        the deck open when the device last slept
/learn/.settings/<name>.json   that deck's study settings
```

- **Deck files** are one `term<TAB>definition` per line, UTF-8, which is what
  Quizlet and Knowt export. Copy one into `/learn/` (File Transfer works) and
  it is a deck. Lines without a tab, or with an empty side, are skipped and
  dropped the next time the device saves the deck.
- **A deck the device cannot load whole** (over 1000 cards, over 512KB, or
  unreadable) opens read-only: it can be studied, never written.
- **From QUIZ:** on the first start, a card that has `/quiz` and no `/learn`
  has the folder renamed whole. v1 progress files are migrated on open
  (learned cards stay learned) and written as v2 at the next save. When both
  folders exist, `/quiz` is left alone and the deck list says decks are there.
- **Progress** is keyed by a fingerprint (64-bit FNV-1a of
  `term\tdefinition`), so it survives cards being added, deleted or
  reordered. Editing a card's text makes it a new card with counts at zero.
- On a card with no deck folder at all, Learn writes the sample `Capitals` deck.

## Settings (per deck)

| Setting | Choices | Default |
|---|---|---|
| Question types | any of multiple choice, written, true or false, flip cards | multiple choice + written |
| Answer with | term, definition, both | term |
| Cards per round | 5, 7, 10, 20 | 7 |
| Shuffle | on / off | on |
| Smart grading | on / off | on |
| Re-type wrong answers | on / off | off |
| I was right button | on / off | on |
| Multiple-choice goal | 1–30 | 15 |
| Written goal | 1–30 | 7 |

The last question type cannot be turned off. RESTART keeps the settings.

## Studying

- **Mastery:** each card counts right answers in two kinds. Multiple choice,
  true or false and flip-card "got it" add to the multiple-choice count;
  typed answers to the written count. A wrong answer takes one away from the
  kind asked (never below zero). A card is learned when either count reaches
  its goal, and stays learned until RESTART or an edit, even if a goal is
  raised later.
- **Question type:** a card is asked by recognition (multiple choice, true or
  false, flip) until its multiple-choice count reaches 3, then typed half the
  time when written is on. Multiple choice and true or false need another card
  with a different answer, so a one-card deck falls back to written or flip.
- **Rounds:** a round takes the next unlearned cards in deck (or shuffled)
  order. Each is asked until answered right once in the round; a miss comes
  back at least two questions later. A recap follows each round; DECK LEARNED
  follows the last.
- **Typed answers:** smart grading ignores case, spacing, punctuation and
  accents (`een` matches `één`, showing the spelling under SPELLED). Off,
  accents and punctuation must match. After a miss, I WAS RIGHT counts it as
  right; with re-type on, the right answer must be typed before going on.
- **Long answers:** card text takes the largest of four Noto Serif sizes that
  holds it. Multiple-choice answers longer than four lines are cut short,
  marked HOLD TO READ; holding one shows it whole.
- The place is saved on every NEXT, on Back, on leaving the app and before
  sleep, mid-round included.

## Keyboard

The search keyboard's QWERTY and symbol pages, plus an accent page behind the
`ÁÉ` key for Dutch and French: `é è ê ë à ç ï ö ü ô / â ä á î í ì ó ò û ù /
ú ÿ œ æ ñ`, with capitals on shift. Limits: term 64 bytes, definition 200,
deck name 32.

## Code

| File | What |
|---|---|
| `LearnCore` | parsing, fingerprints, grading, names, settings, mastery, the round engine `Study` (host-tests/learn) |
| `LearnStore` | every SD read and write |
| `LearnKeyboard` | the keyboard pages and key handling (host-tests/ui) |
| `LearnScreens` | one builder per screen, and the text-fitting ladder (host-tests/ui) |
| `LearnActivity` | the view state machine |

The card cuts (`card_serif_12/16/22/32`) are regenerated with
`tools_local/toybox/gen_card_fonts.sh`.
