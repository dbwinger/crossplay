# Quiz

Knowt-style flashcards on the Apps shelf: decks of cards studied as multiple
choice, then as typed answers, until every card is learned. Decks are built
and edited on the device. The design and its reasons are in
[`docs/superpowers/specs/2026-11-29-quiz-v2-decks-design.md`](../superpowers/specs/2026-11-29-quiz-v2-decks-design.md).

## On the card

```
/quiz/<name>.tsv              one deck; the name is the filename
/quiz/.progress/<name>.json   that deck's saved place
/quiz/.progress/resume        the deck open when the device last slept
```

- **Deck files** are one `term<TAB>definition` per line, UTF-8, which is what
  Quizlet and Knowt export. Copy an export into `/quiz/` and it is a deck.
  Lines without a tab, or with an empty side, are skipped and dropped the next
  time the device saves the deck.
- **A deck the device cannot load whole** (over 1000 cards, over 512KB, or
  unreadable) opens read-only: it can be studied, never written. Split it on a
  computer to edit it here.
- **Progress** is keyed by a fingerprint (64-bit FNV-1a of
  `term\tdefinition`), so it survives cards being added, deleted or reordered.
  Editing a card's text makes it a new card: it comes back unlearned.
  Deleting a progress file only forgets the place; it never touches cards.
- On a card with no decks at all, Quiz writes the sample `Capitals` deck.

## Studying

- Each card is asked as multiple choice first; a right answer brings it back
  five questions later as a typed answer; a right typed answer learns it. A
  miss comes back three questions later in the same mode.
- Typed answers ignore case, spacing, punctuation and accents (`een` matches
  `één`, `coeur` matches `cœur`). When accents were the only difference, the
  verdict shows the right spelling under SPELLED.
- The place is saved on every NEXT, on Back, on leaving the app and before
  sleep. Leaving after answering but before NEXT counts as NEXT. When every
  card is learned the deck shows ALL LEARNED; RESTART forgets the place.

## Keyboard

The search keyboard's QWERTY and symbol pages, plus an accent page behind the
`ÁÉ` key for Dutch and French: `é è ê ë à ç ï ö ü ô / â ä á î í ì ó ò û ù /
ú ÿ œ æ ñ`, with capitals on shift. Limits: term 64 bytes, definition 200,
deck name 32.

## Code

| File | What |
| --- | --- |
| `QuizCore` | parsing, fingerprints, grading, names, `Session` (host-tests/quiz) |
| `QuizStore` | every SD read and write |
| `QuizKeyboard` | the keyboard pages and key handling (host-tests/ui) |
| `QuizScreens` | one builder per screen (host-tests/ui) |
| `QuizActivity` | the view state machine |
