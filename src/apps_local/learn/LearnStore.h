#pragma once

// LEARN on the card: every SD read and write the app makes.
//
//   /learn/<name>.tsv              a deck, term<TAB>definition per line
//   /learn/.progress/<name>.json   that deck's saved place
//   /learn/.progress/resume        the deck open when the device went to sleep
//   /learn/.settings/<name>.json   that deck's study settings
//
// Every write goes to "<path>.tmp" first and replaces the file whole, so a
// power loss leaves the old file or the new one, never half of one.

#include <string>
#include <vector>

#include "LearnCore.h"

namespace learnstore {

// Deck names, sorted with ASCII case folded, at most 200. Moves v2's /quiz to
// /learn when only /quiz exists, creates the folders, recovers a
// "<name>.tsv.tmp" whose .tsv is missing, and on a card that never had either
// folder writes the sample deck as "Capitals".
std::vector<std::string> listDecks();

// After listDecks(): /learn already existed and /quiz still holds decks, which
// the deck list says rather than leaving them looking lost.
bool oldDecksLeft();
// After listDecks(): /quiz could not be moved to /learn, so no decks are shown.
bool folderError();

struct LoadedDeck {
  std::vector<learn::Card> cards;
  // The file could not be read whole (too big, unreadable, past the card cap,
  // or holding no cards at all). Nothing may ever write it: the next save
  // would lose what is in it.
  bool readOnly = false;
};

LoadedDeck loadDeck(const std::string& name);
bool saveDeck(const std::string& name, const std::vector<learn::Card>& cards);

// False, with `out` empty, when there is no usable saved place. A v1 file
// (from the QUIZ app) is migrated under `settings`; the next save writes v2.
bool loadProgress(const std::string& name, const learn::Settings& settings, learn::Progress& out);
bool saveProgress(const std::string& name, const learn::Progress& progress);

// False, with `out` at the defaults, when the deck has no usable settings file.
bool loadSettings(const std::string& name, learn::Settings& out);
bool saveSettings(const std::string& name, const learn::Settings& settings);
void deleteProgress(const std::string& name);

// A deck file (or its unfinished .tmp) by this name is on the card, as FAT
// sees names: case folded, accented capitals included.
bool deckExists(const std::string& name);

bool renameDeck(const std::string& from, const std::string& to);
bool deleteDeck(const std::string& name);

void setResumeDeck(const std::string& name);
// The deck recorded by setResumeDeck, once: reading it deletes the record.
std::string takeResumeDeck();

}  // namespace learnstore
