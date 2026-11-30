#include "QuizActivity.h"

#include <Arduino.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "QuizScreens.h"

namespace fui = freeink::ui;

namespace {

// Jersey for the device's own words, the reading serif for the cards'.
toybox::Faces quizFaces() {
  return toybox::Faces{toybox::kButtonFontId, toybox::kReadingFontId, toybox::kDisplayFontId};
}

uint32_t freshSeed() { return static_cast<uint32_t>(millis()) * 2654435761u + 1u; }

int pagesFor(const int count, const int perPage) { return count <= 0 ? 1 : (count + perPage - 1) / perPage; }

std::string asciiUpper(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

}  // namespace

std::unique_ptr<Activity> QuizActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<QuizActivity>(renderer, mappedInput);
}

// --- Lifecycle ----------------------------------------------------------------------

void QuizActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  refreshDeckList();
  const std::string resume = quizstore::takeResumeDeck();
  bool resumed = false;
  for (const std::string& name : decks) resumed = resumed || name == resume;
  if (resumed) {
    openDeck(resume);
  } else {
    show(View::DeckList);
  }
}

void QuizActivity::onExit() {
  if (view == View::Study) saveStudy();
  Activity::onExit();
}

void QuizActivity::prepareForSleep() {
  if (view == View::Study) saveStudy();
  if (view != View::DeckList && !deckName.empty()) quizstore::setResumeDeck(deckName);
}

bool QuizActivity::handleHomeGesture() {
  if ((view == View::Editor && editorDirty()) || (view == View::Name && nameDirty())) {
    RenderLock lock;
    back();
    return true;
  }
  return false;
}

bool QuizActivity::preventAutoSleep() {
  if (view == View::Editor) return editorDirty();
  if (view == View::Name) return nameDirty();
  return view == View::Confirm && (pending == Pending::DiscardEdit || pending == Pending::DiscardName);
}

void QuizActivity::show(const View next) {
  view = next;
  kb.page = quizkb::Page::Letters;
  kb.shifted = false;
  interactionsReady = false;
  requestUpdate();
}

// --- Decks ----------------------------------------------------------------------------

void QuizActivity::refreshDeckList() {
  decks = quizstore::listDecks();
  deckCounts.assign(decks.size(), std::string());
  countsDirty = true;
  const int pages = pagesFor(static_cast<int>(decks.size()), quizui::kDeckRowsPerPage);
  if (deckPage >= pages) deckPage = pages - 1;
}

// Only the page on screen: reading every deck to open the list would cost a
// file per deck on a slow card. Runs in loop(), off the render task; the card
// reads happen unlocked and only the finished strings go in under the lock.
void QuizActivity::computeVisibleCounts() {
  countsDirty = false;
  const int first = deckPage * quizui::kDeckRowsPerPage;
  const int last = std::min(static_cast<int>(decks.size()), first + quizui::kDeckRowsPerPage);
  std::vector<std::pair<int, std::string>> found;
  for (int i = first; i < last; ++i) {
    if (!deckCounts[static_cast<size_t>(i)].empty()) continue;
    const quizstore::LoadedDeck d = quizstore::loadDeck(decks[static_cast<size_t>(i)]);
    std::vector<uint64_t> p;
    for (const int index : quiz::uniqueCards(d.cards)) {
      p.push_back(quiz::fingerprint(d.cards[static_cast<size_t>(index)]));
    }
    quiz::Progress saved;
    quizstore::loadProgress(decks[static_cast<size_t>(i)], saved);
    char text[24];
    snprintf(text, sizeof(text), "%d/%d", quiz::learnedCount(p, saved), static_cast<int>(p.size()));
    found.emplace_back(i, text);
  }
  if (found.empty()) return;
  {
    RenderLock lock;
    for (auto& entry : found) deckCounts[static_cast<size_t>(entry.first)] = std::move(entry.second);
  }
  requestUpdate();
}

void QuizActivity::rebuildPrints() {
  studyCards = quiz::uniqueCards(deck.cards);
  prints.clear();
  prints.reserve(studyCards.size());
  for (const int index : studyCards) prints.push_back(quiz::fingerprint(deck.cards[static_cast<size_t>(index)]));
}

void QuizActivity::openDeck(const std::string& name) {
  deckName = name;
  deck = quizstore::loadDeck(name);
  rebuildPrints();
  hasProgress = quizstore::loadProgress(name, progress);
  cardsPage = 0;
  show(View::Deck);
}

void QuizActivity::reconcileProgress() {
  if (!hasProgress) return;
  quiz::Session place;
  place.restore(prints, progress, 1);
  progress = place.snapshot(prints, false);
  quizstore::saveProgress(deckName, progress);
}

void QuizActivity::startNewDeck() {
  renaming = false;
  nameText.clear();
  originalName.clear();
  nameError.clear();
  show(View::Name);
}

void QuizActivity::startRename() {
  if (deck.readOnly) {
    LOG_ERR("QUIZ", "Refusing to rename read-only deck %s", deckName.c_str());
    return;
  }
  renaming = true;
  nameText = deckName;
  originalName = deckName;
  nameError.clear();
  show(View::Name);
}

void QuizActivity::submitName() {
  const quiz::NameError error = quiz::validateDeckName(nameText, decks, renaming ? deckName : std::string());
  if (error != quiz::NameError::None) {
    nameError = quiz::nameErrorText(error);
    requestUpdate();
    return;
  }
  const std::string name = quiz::trimName(nameText);
  // The list can miss a file (past the 200 it shows, or a leftover .tmp), and
  // FAT matches names case-blind: ask the card itself before writing.
  const bool sameDeck = renaming && quiz::validateDeckName(name, {deckName}) == quiz::NameError::Taken;
  if (!sameDeck && quizstore::deckExists(name)) {
    nameError = quiz::nameErrorText(quiz::NameError::Taken);
    requestUpdate();
    return;
  }
  if (renaming) {
    if (name != deckName) {
      if (!quizstore::renameDeck(deckName, name)) {
        nameError = "COULDN'T RENAME";
        requestUpdate();
        return;
      }
      deckName = name;
    }
    refreshDeckList();
    show(View::Deck);
    return;
  }
  if (!quizstore::saveDeck(name, {})) {
    nameError = "COULDN'T SAVE";
    requestUpdate();
    return;
  }
  refreshDeckList();
  openDeck(name);
}

void QuizActivity::deleteDeckConfirmed() {
  if (deck.readOnly) {
    LOG_ERR("QUIZ", "Refusing to delete read-only deck %s", deckName.c_str());
    show(View::Deck);
    return;
  }
  if (!quizstore::deleteDeck(deckName)) {
    show(View::Deck);
    return;
  }
  deckName.clear();
  refreshDeckList();
  show(View::DeckList);
}

// --- Studying -------------------------------------------------------------------------

const quiz::Card& QuizActivity::studyCard(const int studyIndex) const {
  return deck.cards[static_cast<size_t>(studyCards[static_cast<size_t>(studyIndex)])];
}

void QuizActivity::startStudy() {
  if (prints.empty()) return;
  session.restore(prints, hasProgress ? progress : quiz::Progress{}, freshSeed());
  answered = false;
  chosen = -1;
  typed.clear();
  show(View::Study);
}

void QuizActivity::saveStudy() {
  progress = session.snapshot(prints, answered);
  hasProgress = quizstore::saveProgress(deckName, progress) || hasProgress;
}

void QuizActivity::choose(const int option) {
  if (session.finished()) return;
  const quiz::Question& q = session.current();
  if (answered || q.mode != quiz::Mode::Choice || option < 0 || option >= q.optionCount) return;
  chosen = option;
  // By text, not by card: two cards can share a term.
  lastCorrect = quiz::choiceMatches(studyCard(q.options[option]).term, studyCard(q.card).term);
  showSpelling = false;
  session.grade(lastCorrect);
  answered = true;
  requestUpdate();
}

void QuizActivity::submitTyped() {
  const std::string& term = studyCard(session.current().card).term;
  lastCorrect = quiz::answersMatch(typed, term);
  showSpelling = lastCorrect && quiz::accentsDiffer(typed, term);
  session.grade(lastCorrect);
  answered = true;
  interactionsReady = false;
  requestUpdate();
}

void QuizActivity::advance() {
  if (!answered) return;
  session.next();
  answered = false;
  chosen = -1;
  typed.clear();
  saveStudy();
  show(View::Study);
}

// --- Cards -----------------------------------------------------------------------------

void QuizActivity::openEditor(const int index) {
  if (deck.readOnly) return;
  editIndex = index;
  if (index >= 0 && index < static_cast<int>(deck.cards.size())) {
    editTerm = deck.cards[static_cast<size_t>(index)].term;
    editDefinition = deck.cards[static_cast<size_t>(index)].definition;
  } else {
    editIndex = -1;
    editTerm.clear();
    editDefinition.clear();
  }
  originalTerm = editTerm;
  originalDefinition = editDefinition;
  editFocus = 0;
  termMissing = definitionMissing = false;
  editError = "";
  show(View::Editor);
}

bool QuizActivity::editorDirty() const { return editTerm != originalTerm || editDefinition != originalDefinition; }

bool QuizActivity::nameDirty() const { return nameText != originalName; }

void QuizActivity::saveCard() {
  const quiz::Card card{quiz::trimName(editTerm), quiz::trimName(editDefinition)};
  termMissing = card.term.empty();
  definitionMissing = card.definition.empty();
  if (termMissing || definitionMissing) {
    editFocus = termMissing ? 0 : 1;
    requestUpdate();
    return;
  }
  if (deck.readOnly) {
    LOG_ERR("QUIZ", "Refusing to write read-only deck %s", deckName.c_str());
    return;
  }
  std::vector<quiz::Card> next = deck.cards;
  int at = editIndex;
  if (at >= 0 && at < static_cast<int>(next.size())) {
    next[static_cast<size_t>(at)] = card;
  } else {
    next.push_back(card);
    at = static_cast<int>(next.size()) - 1;
  }
  if (!quizstore::saveDeck(deckName, next)) {
    LOG_ERR("QUIZ", "Card not saved to %s", deckName.c_str());
    editError = "COULDN'T SAVE";
    requestUpdate();
    return;
  }
  deck.cards = std::move(next);
  rebuildPrints();
  reconcileProgress();
  cardsPage = at / quizui::kCardRowsPerPage;
  show(View::Cards);
}

void QuizActivity::deleteCardConfirmed() {
  if (deck.readOnly || editIndex < 0 || editIndex >= static_cast<int>(deck.cards.size())) {
    show(View::Cards);
    return;
  }
  std::vector<quiz::Card> next = deck.cards;
  next.erase(next.begin() + editIndex);
  if (!quizstore::saveDeck(deckName, next)) {
    LOG_ERR("QUIZ", "Card not deleted from %s", deckName.c_str());
    editError = "COULDN'T DELETE";
    show(View::Editor);
    return;
  }
  deck.cards = std::move(next);
  rebuildPrints();
  reconcileProgress();
  cardsPage = std::min(cardsPage, pagesFor(static_cast<int>(deck.cards.size()), quizui::kCardRowsPerPage) - 1);
  show(View::Cards);
}

// --- Input -----------------------------------------------------------------------------

void QuizActivity::ask(const Pending what, const std::string& question, const char* label) {
  pending = what;
  confirmReturn = view;
  confirmQuestion = question;
  confirmLabel = label;
  show(View::Confirm);
}

void QuizActivity::confirmed() {
  const Pending what = pending;
  pending = Pending::None;
  switch (what) {
    case Pending::DeleteDeck:
      deleteDeckConfirmed();
      return;
    case Pending::DeleteCard:
      deleteCardConfirmed();
      return;
    case Pending::DiscardEdit:
      show(View::Cards);
      return;
    case Pending::DiscardName:
      show(renaming ? View::Deck : View::DeckList);
      return;
    case Pending::None:
      show(confirmReturn);
      return;
  }
}

void QuizActivity::back() {
  switch (view) {
    case View::DeckList:
      shelf::leave(renderer, mappedInput);
      return;
    case View::Deck:
      deckName.clear();
      refreshDeckList();
      show(View::DeckList);
      return;
    case View::Study:
      saveStudy();
      show(View::Deck);
      return;
    case View::Cards:
      show(View::Deck);
      return;
    case View::Editor:
      if (editorDirty()) {
        ask(Pending::DiscardEdit, "DISCARD CHANGES?", "DISCARD");
      } else {
        show(View::Cards);
      }
      return;
    case View::Name:
      if (nameDirty()) {
        ask(Pending::DiscardName, "DISCARD CHANGES?", "DISCARD");
      } else {
        show(renaming ? View::Deck : View::DeckList);
      }
      return;
    case View::Confirm:
      pending = Pending::None;
      show(confirmReturn);
      return;
  }
}

void QuizActivity::turnPage(const int delta) {
  if (view == View::DeckList) {
    const int pages = pagesFor(static_cast<int>(decks.size()), quizui::kDeckRowsPerPage);
    const int next = std::max(0, std::min(pages - 1, deckPage + delta));
    if (next == deckPage) return;
    deckPage = next;
    countsDirty = true;
  } else if (view == View::Cards) {
    const int pages = pagesFor(static_cast<int>(deck.cards.size()), quizui::kCardRowsPerPage);
    const int next = std::max(0, std::min(pages - 1, cardsPage + delta));
    if (next == cardsPage) return;
    cardsPage = next;
  } else {
    return;
  }
  interactionsReady = false;
  requestUpdate();
}

void QuizActivity::routeAction(const int action, const int value) {
  switch (action) {
    case quizui::ActionOpenDeck:
      if (value >= 0 && value < static_cast<int>(decks.size())) openDeck(decks[static_cast<size_t>(value)]);
      return;
    case quizui::ActionNewDeck:
      startNewDeck();
      return;
    case quizui::ActionPage:
      turnPage(value - (view == View::DeckList ? deckPage : cardsPage));
      return;
    case quizui::ActionStudy:
      startStudy();
      return;
    case quizui::ActionRestart:
      quizstore::deleteProgress(deckName);
      progress = quiz::Progress{};
      hasProgress = false;
      startStudy();
      return;
    case quizui::ActionCards:
      show(View::Cards);
      return;
    case quizui::ActionRename:
      startRename();
      return;
    case quizui::ActionDeleteDeck: {
      if (deck.readOnly) return;
      char question[96];
      snprintf(question, sizeof(question), "DELETE %s? %d CARDS", asciiUpper(deckName).c_str(),
               static_cast<int>(deck.cards.size()));
      ask(Pending::DeleteDeck, question, "DELETE");
      return;
    }
    case quizui::ActionOpenCard:
      openEditor(value);
      return;
    case quizui::ActionAddCard:
      openEditor(-1);
      return;
    case quizui::ActionFocusTerm:
    case quizui::ActionFocusDefinition:
      editFocus = action == quizui::ActionFocusTerm ? 0 : 1;
      requestUpdate();
      return;
    case quizui::ActionSave:
      saveCard();
      return;
    case quizui::ActionDeleteCard:
      ask(Pending::DeleteCard, "DELETE THIS CARD?", "DELETE");
      return;
    case quizui::ActionConfirm:
      confirmed();
      return;
    case quizui::ActionCancel:
      back();
      return;
    case quizui::ActionChoose:
      choose(value);
      return;
    case quizui::ActionNext:
      advance();
      return;
    case quizui::ActionBackToDeck:
      show(View::Deck);
      return;
    default:
      return;
  }
}

void QuizActivity::handleKey(const int value) {
  std::string* text = nullptr;
  size_t limit = 0;
  switch (view) {
    case View::Study:
      if (session.finished()) return;
      text = &typed;
      limit = quiz::typedLimit(studyCard(session.current().card).term);
      break;
    case View::Editor:
      text = editFocus == 0 ? &editTerm : &editDefinition;
      limit = editFocus == 0 ? quiz::kMaxTermBytes : quiz::kMaxDefinitionBytes;
      break;
    case View::Name:
      text = &nameText;
      limit = quiz::kMaxNameBytes;
      break;
    default:
      return;
  }
  switch (quizkb::applyKey(kb, *text, value, limit)) {
    case quizkb::KeyResult::Submit:
      if (view == View::Study) {
        submitTyped();
      } else if (view == View::Editor && editFocus == 0) {
        editFocus = 1;
        requestUpdate();
      } else if (view == View::Editor) {
        saveCard();
      } else {
        submitName();
      }
      return;
    case quizkb::KeyResult::Ignored:
      return;
    case quizkb::KeyResult::Edited:
      if (view == View::Name) nameError.clear();
      requestUpdate();
      return;
    case quizkb::KeyResult::Relayout:
      requestUpdate();
      return;
  }
}

bool QuizActivity::keyboardVisible() const {
  if (view == View::Editor || view == View::Name) return true;
  return view == View::Study && !session.finished() && session.current().mode == quiz::Mode::Written && !answered;
}

// Every change to what render() reads happens under RenderLock: the render
// task draws from these strings and the keyboard layout while the loop runs.
void QuizActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view == View::DeckList) {
      shelf::leave(renderer, mappedInput);
      return;
    }
    RenderLock lock;
    back();
    return;
  }
  if (view == View::Study && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    RenderLock lock;
    advance();
    return;
  }
  if (view == View::DeckList && countsDirty) {
    computeVisibleCounts();
    return;
  }
  if (view == View::DeckList || view == View::Cards) {
    const MappedInputManager::SwipeDir swipe = mappedInput.wasSwipe();
    if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
        mappedInput.wasReleased(MappedInputManager::Button::PageForward) || swipe == MappedInputManager::SwipeDir::Up) {
      RenderLock lock;
      turnPage(1);
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
        mappedInput.wasReleased(MappedInputManager::Button::PageBack) ||
        swipe == MappedInputManager::SwipeDir::Down) {
      RenderLock lock;
      turnPage(-1);
      return;
    }
  }

  int tapX = 0;
  int tapY = 0;
  if (!mappedInput.wasScreenTapped(tapX, tapY)) return;
  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);

  if (keyboardVisible()) {
    const fui::ActionEvent key = keyboardTable.routePublished(input);
    if (key.action == quizui::ActionKey) {
      RenderLock lock;
      handleKey(static_cast<int>(key.value));
      return;
    }
  }
  if (!interactionsReady) return;
  const fui::ActionEvent event = interactions.route(input);
  RenderLock lock;
  routeAction(static_cast<int>(event.action), static_cast<int>(event.value));
}

// --- Drawing ---------------------------------------------------------------------------

void QuizActivity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, quizFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions);
  toybox::Screen screen(frame);
  const bool keyboard = keyboardVisible();
  const int16_t keyboardTop =
      keyboard ? static_cast<int16_t>(toybox::searchKeyboardRect(renderer, quizkb::layoutFor(kb)).y) : 0;

  switch (view) {
    case View::DeckList: {
      quizui::DeckListModel model;
      model.page = deckPage;
      model.pageCount = pagesFor(static_cast<int>(decks.size()), quizui::kDeckRowsPerPage);
      model.firstIndex = deckPage * quizui::kDeckRowsPerPage;
      for (int i = model.firstIndex; i < static_cast<int>(decks.size()) && model.rowCount < quizui::kDeckRowsPerPage;
           ++i) {
        model.rows[model.rowCount++] = {decks[static_cast<size_t>(i)].c_str(),
                                        deckCounts[static_cast<size_t>(i)].c_str()};
      }
      quizui::buildDeckList(screen, model);
      break;
    }
    case View::Deck: {
      quizui::DeckModel model;
      model.name = deckName.c_str();
      model.total = static_cast<int>(prints.size());
      model.learned = hasProgress ? quiz::learnedCount(prints, progress) : 0;
      model.hasProgress = hasProgress && (model.learned > 0 || !progress.queue.empty() || progress.answered > 0);
      model.complete = model.total > 0 && model.learned == model.total;
      model.readOnly = deck.readOnly;
      model.answered = progress.answered;
      model.right = progress.right;
      quizui::buildDeck(screen, model);
      break;
    }
    case View::Study: {
      quizui::QuizModel model;
      model.learned = session.learned();
      model.total = session.total();
      model.answeredCount = session.answered();
      model.answeredRight = session.answeredRight();
      if (session.finished()) {
        model.view = quizui::View::Done;
      } else {
        const quiz::Question& q = session.current();
        const quiz::Card& card = studyCard(q.card);
        model.view = q.mode == quiz::Mode::Choice ? quizui::View::Choice : quizui::View::Written;
        model.prompt = card.definition.c_str();
        model.answer = card.term.c_str();
        model.optionCount = q.optionCount;
        model.correctOption = q.correctOption;
        for (int i = 0; i < q.optionCount; ++i) model.options[i] = studyCard(q.options[i]).term.c_str();
        model.answered = answered;
        model.correct = lastCorrect;
        model.showSpelling = showSpelling;
        model.chosen = chosen;
        model.typed = typed.c_str();
        model.keyboardTop = keyboardTop;
      }
      quizui::buildQuiz(screen, model);
      break;
    }
    case View::Cards: {
      quizui::CardListModel model;
      model.title = deckName.c_str();
      model.total = static_cast<int>(deck.cards.size());
      model.readOnly = deck.readOnly;
      model.page = cardsPage;
      model.pageCount = pagesFor(model.total, quizui::kCardRowsPerPage);
      model.firstIndex = cardsPage * quizui::kCardRowsPerPage;
      for (int i = model.firstIndex; i < model.total && model.rowCount < quizui::kCardRowsPerPage; ++i) {
        const quiz::Card& card = deck.cards[static_cast<size_t>(i)];
        model.rows[model.rowCount++] = {card.term.c_str(), card.definition.c_str()};
      }
      quizui::buildCardList(screen, model);
      break;
    }
    case View::Editor: {
      quizui::EditorModel model;
      model.isNew = editIndex < 0;
      model.term = editTerm.c_str();
      model.definition = editDefinition.c_str();
      model.focus = editFocus;
      model.termMissing = termMissing;
      model.definitionMissing = definitionMissing;
      model.error = editError;
      model.keyboardTop = keyboardTop;
      quizui::buildEditor(screen, model);
      break;
    }
    case View::Name: {
      quizui::NameModel model;
      model.title = renaming ? "RENAME" : "NEW DECK";
      model.name = nameText.c_str();
      model.error = nameError.c_str();
      model.keyboardTop = keyboardTop;
      quizui::buildName(screen, model);
      break;
    }
    case View::Confirm: {
      quizui::ConfirmModel model;
      model.question = confirmQuestion.c_str();
      model.confirmLabel = confirmLabel;
      quizui::buildConfirm(screen, model);
      break;
    }
  }
  interactionsReady = true;
  toybox::reportOverflow(interactions, "Quiz");
  if (keyboard) {
    toybox::drawSearchKeyboard(renderer, quizkb::layoutFor(kb), kb.page == quizkb::Page::Symbols, quizui::ActionKey,
                               keyboardTable);
  }
  renderer.displayBuffer();
}
