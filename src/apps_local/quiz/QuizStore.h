#pragma once

// QUIZ on the card: every SD read and write the app makes.
//
//   /quiz/<name>.tsv              a deck, term<TAB>definition per line
//   /quiz/.progress/<name>.json   that deck's saved place
//   /quiz/.progress/resume        the deck open when the device went to sleep
//
// Every write goes to "<path>.tmp" first and replaces the file whole, so a
// power loss leaves the old file or the new one, never half of one.

#include <string>
#include <vector>

#include "QuizCore.h"

namespace quizstore {

// Deck names, sorted with ASCII case folded, at most 200. Creates the folders,
// recovers a "<name>.tsv.tmp" whose .tsv is missing, and on a card that has
// never had a /quiz folder writes the sample deck as "Capitals".
std::vector<std::string> listDecks();

struct LoadedDeck {
  std::vector<quiz::Card> cards;
  // The file could not be read whole (too big, unreadable, past the card cap,
  // or holding no cards at all). Nothing may ever write it: the next save
  // would lose what is in it.
  bool readOnly = false;
};

LoadedDeck loadDeck(const std::string& name);
bool saveDeck(const std::string& name, const std::vector<quiz::Card>& cards);

// False, with `out` empty, when there is no usable saved place.
bool loadProgress(const std::string& name, quiz::Progress& out);
bool saveProgress(const std::string& name, const quiz::Progress& progress);
void deleteProgress(const std::string& name);

// A deck file (or its unfinished .tmp) by this name is on the card, as FAT
// sees names: case folded, accented capitals included.
bool deckExists(const std::string& name);

bool renameDeck(const std::string& from, const std::string& to);
bool deleteDeck(const std::string& name);

void setResumeDeck(const std::string& name);
// The deck recorded by setResumeDeck, once: reading it deletes the record.
std::string takeResumeDeck();

}  // namespace quizstore
