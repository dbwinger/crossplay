#include "LearnActivity.h"

#include <Arduino.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <unordered_map>

#include "../Shelf.h"
#include "../ui/HwKeyboardLink.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "../wallet/WalletStore.h"
#include "LearnScreens.h"

namespace fui = freeink::ui;

namespace {

// Jersey for the device's own words, the reading serif for the cards'.
toybox::Faces learnFaces() {
  return toybox::Faces{toybox::kButtonFontId, toybox::kReadingFontId, toybox::kDisplayFontId};
}

// Card text, largest first: every cut carries the accents Dutch and French use.
constexpr int kCardLadder[] = {toybox::kCardSerif32FontId, toybox::kCardSerif22FontId, toybox::kCardSerif16FontId,
                               toybox::kCardSerif12FontId};

void bindBody(void* ctx, const int gfxFontId) {
  static_cast<fui::GfxRendererTarget*>(ctx)->setFont(fui::GfxRendererTarget::FONT_BODY, gfxFontId);
}

uint32_t freshSeed() { return static_cast<uint32_t>(millis()) * 2654435761u + 1u; }

int pagesFor(const int count, const int perPage) { return count <= 0 ? 1 : (count + perPage - 1) / perPage; }

std::string asciiUpper(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

void countsText(char* out, const size_t size, const learn::CardState& c, const learn::Settings& s) {
  if (c.learned) {
    snprintf(out, size, "LEARNED");
  } else {
    snprintf(out, size, "%d/%d  %d/%d", c.mc, s.mcGoal, c.written, s.writtenGoal);
  }
}

}  // namespace

std::unique_ptr<Activity> LearnActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<LearnActivity>(renderer, mappedInput);
}

// --- Lifecycle ----------------------------------------------------------------------

void LearnActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  refreshDeckList();
  const std::string resume = learnstore::takeResumeDeck();
  bool resumed = false;
  for (const std::string& name : decks) resumed = resumed || name == resume;
  if (resumed) {
    openDeck(resume);
  } else {
    show(View::DeckList);
  }
}

void LearnActivity::onExit() {
  if (view == View::Study) saveStudy();
  Activity::onExit();
}

void LearnActivity::prepareForSleep() {
  if (view == View::Study) saveStudy();
  if (view != View::DeckList && !deckName.empty()) learnstore::setResumeDeck(deckName);
}

bool LearnActivity::handleHomeGesture() {
  if ((view == View::Editor && editorDirty()) || (view == View::Name && nameDirty())) {
    RenderLock lock;
    back();
    return true;
  }
  return false;
}

bool LearnActivity::preventAutoSleep() {
  if (view == View::Editor) return editorDirty();
  if (view == View::Name) return nameDirty();
  return view == View::Confirm && (pending == Pending::DiscardEdit || pending == Pending::DiscardName);
}

void LearnActivity::show(const View next) {
  view = next;
  accentsOpen = false;
  kb.page = learnkb::Page::Letters;
  kb.shifted = false;
  interactionsReady = false;
  requestUpdate();
}

// --- Decks ----------------------------------------------------------------------------

void LearnActivity::refreshDeckList() {
  decks = learnstore::listDecks();
  deckNotice = learnstore::folderError()    ? "COULDN'T MOVE THE QUIZ FOLDER"
               : learnstore::oldDecksLeft() ? "OLD DECKS ARE IN THE QUIZ FOLDER"
                                            : "";
  deckCounts.assign(decks.size(), std::string());
  countsDirty = true;
  const int pages = pagesFor(static_cast<int>(decks.size()), learnui::kDeckRowsPerPage);
  if (deckPage >= pages) deckPage = pages - 1;
}

// Only the page on screen: reading every deck to open the list would cost a
// file per deck on a slow card. Runs in loop(), off the render task; the card
// reads happen unlocked and only the finished strings go in under the lock.
void LearnActivity::computeVisibleCounts() {
  countsDirty = false;
  const int first = deckPage * learnui::kDeckRowsPerPage;
  const int last = std::min(static_cast<int>(decks.size()), first + learnui::kDeckRowsPerPage);
  std::vector<std::pair<int, std::string>> found;
  found.reserve(learnui::kDeckRowsPerPage);
  for (int i = first; i < last; ++i) {
    if (!deckCounts[static_cast<size_t>(i)].empty()) continue;
    const std::string& name = decks[static_cast<size_t>(i)];
    const learnstore::LoadedDeck d = learnstore::loadDeck(name);
    std::vector<uint64_t> p;
    const std::vector<int> unique = learn::uniqueCards(d.cards);
    p.reserve(unique.size());
    for (const int index : unique) p.push_back(learn::fingerprint(d.cards[static_cast<size_t>(index)]));
    learn::Settings s;
    learnstore::loadSettings(name, s);
    learn::Progress saved;
    learnstore::loadProgress(name, s, saved);
    char text[24];
    snprintf(text, sizeof(text), "%d/%d", learn::learnedCount(p, saved, s), static_cast<int>(p.size()));
    found.emplace_back(i, text);
  }
  if (found.empty()) return;
  {
    RenderLock lock;
    for (auto& entry : found) deckCounts[static_cast<size_t>(entry.first)] = std::move(entry.second);
  }
  requestUpdate();
}

void LearnActivity::rebuildPrints() {
  studyCards = learn::uniqueCards(deck.cards);
  prints.clear();
  prints.reserve(studyCards.size());
  for (const int index : studyCards) prints.push_back(learn::fingerprint(deck.cards[static_cast<size_t>(index)]));
}

void LearnActivity::openDeck(const std::string& name) {
  deckName = name;
  deck = learnstore::loadDeck(name);
  rebuildPrints();
  learnstore::loadSettings(name, settings);
  hasProgress = learnstore::loadProgress(name, settings, progress);
  cardsPage = 0;
  show(View::Deck);
}

void LearnActivity::reconcileProgress() {
  if (!hasProgress) return;
  progress = learn::prune(progress, prints);
  learnstore::saveProgress(deckName, progress);
}

void LearnActivity::startNewDeck() {
  renaming = false;
  nameText.clear();
  originalName.clear();
  nameError.clear();
  show(View::Name);
}

void LearnActivity::startRename() {
  if (deck.readOnly) {
    LOG_ERR("LEARN", "Refusing to rename read-only deck %s", deckName.c_str());
    return;
  }
  renaming = true;
  nameText = deckName;
  originalName = deckName;
  nameError.clear();
  show(View::Name);
}

void LearnActivity::submitName() {
  const learn::NameError error = learn::validateDeckName(nameText, decks, renaming ? deckName : std::string());
  if (error != learn::NameError::None) {
    nameError = learn::nameErrorText(error);
    requestUpdate();
    return;
  }
  const std::string name = learn::trimName(nameText);
  // The list can miss a file (past the 200 it shows, or a leftover .tmp), and
  // FAT matches names case-blind: ask the card itself before writing.
  const bool sameDeck = renaming && learn::validateDeckName(name, {deckName}) == learn::NameError::Taken;
  if (!sameDeck && learnstore::deckExists(name)) {
    nameError = learn::nameErrorText(learn::NameError::Taken);
    requestUpdate();
    return;
  }
  if (renaming) {
    if (name != deckName) {
      if (!learnstore::renameDeck(deckName, name)) {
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
  if (!learnstore::saveDeck(name, {})) {
    nameError = "COULDN'T SAVE";
    requestUpdate();
    return;
  }
  refreshDeckList();
  openDeck(name);
}

void LearnActivity::deleteDeckConfirmed() {
  if (deck.readOnly) {
    LOG_ERR("LEARN", "Refusing to delete read-only deck %s", deckName.c_str());
    show(View::Deck);
    return;
  }
  if (!learnstore::deleteDeck(deckName)) {
    show(View::Deck);
    return;
  }
  deckName.clear();
  refreshDeckList();
  show(View::DeckList);
}

// --- Settings -------------------------------------------------------------------------

void LearnActivity::changeSetting(const int id) {
  settingsRefused = false;
  switch (static_cast<learnui::SettingId>(id)) {
    case learnui::SettingId::Choice:
    case learnui::SettingId::Written:
    case learnui::SettingId::TrueFalse:
    case learnui::SettingId::Flip: {
      const auto type = static_cast<learn::QType>(id);
      settingsRefused = !learn::setType(settings, type, !settings.types[id]);
      break;
    }
    case learnui::SettingId::AnswerWith:
      settings.answerWith = settings.answerWith == learn::AnswerWith::Term         ? learn::AnswerWith::Definition
                            : settings.answerWith == learn::AnswerWith::Definition ? learn::AnswerWith::Both
                                                                                   : learn::AnswerWith::Term;
      break;
    case learnui::SettingId::RoundLength:
      settings.roundLength = learn::nextRoundLength(settings.roundLength);
      break;
    case learnui::SettingId::Shuffle:
      settings.shuffle = !settings.shuffle;
      break;
    case learnui::SettingId::Smart:
      settings.smartGrading = !settings.smartGrading;
      break;
    case learnui::SettingId::Retype:
      settings.retype = !settings.retype;
      break;
    case learnui::SettingId::Override:
      settings.allowOverride = !settings.allowOverride;
      break;
    default:
      return;
  }
  settingsChanged(false);
}

void LearnActivity::stepGoal(const int step) {
  uint8_t& goal = step == learnui::McDown || step == learnui::McUp ? settings.mcGoal : settings.writtenGoal;
  const bool up = step == learnui::McUp || step == learnui::WrittenUp;
  if (up && goal < learn::kMaxGoal) {
    ++goal;
  } else if (!up && goal > learn::kMinGoal) {
    --goal;
  } else {
    return;
  }
  settingsRefused = false;
  settingsChanged(!up);
}

void LearnActivity::settingsChanged(const bool goalLowered) {
  settings = learn::sanitized(settings);
  if (!learnstore::saveSettings(deckName, settings)) LOG_ERR("LEARN", "Settings not saved for %s", deckName.c_str());
  // A lowered goal learns what now meets it, for good: raising it again later
  // must not take those cards back.
  if (goalLowered && hasProgress) {
    for (auto& entry : progress.cards) learn::relearn(entry.second, settings);
    learnstore::saveProgress(deckName, progress);
  }
  requestUpdate();
}

// --- Studying -------------------------------------------------------------------------

void LearnActivity::resetQuestion() {
  answered = false;
  lastCorrect = false;
  showSpelling = false;
  flipped = false;
  retypeNext = false;
  retyping = false;
  chosen = -1;
  peekOption = -1;
  accentsOpen = false;
  typed.clear();
}

void LearnActivity::peek(const int option) {
  if (study.phase() != learn::Phase::Asking) return;
  const learn::Question& q = study.current();
  if (q.type != learn::QType::Choice || option < 0 || option >= q.optionCount) return;
  peekOption = option;
  interactionsReady = false;
  requestUpdate();
}

void LearnActivity::closePeek() {
  peekOption = -1;
  interactionsReady = false;
  requestUpdate();
}

void LearnActivity::startStudy() {
  if (prints.empty()) return;
  study.restore(deck.cards, studyCards, prints, hasProgress ? progress : learn::Progress{}, settings, freshSeed());
  resetQuestion();
  show(View::Study);
}

void LearnActivity::saveStudy() {
  progress = study.snapshot();
  hasProgress = learnstore::saveProgress(deckName, progress) || hasProgress;
}

void LearnActivity::choose(const int option) {
  if (study.phase() != learn::Phase::Asking || answered) return;
  const learn::Question& q = study.current();
  if (q.type != learn::QType::Choice || option < 0 || option >= q.optionCount) return;
  chosen = option;
  // By text, not by card: two cards can share an answer.
  lastCorrect = learn::choiceMatches(study.answerOf(q.options[option], q.dir), study.answerOf(q.card, q.dir));
  study.grade(lastCorrect);
  pay();
  answered = true;
  requestUpdate();
}

void LearnActivity::answerTrueFalse(const bool saysTrue) {
  if (study.phase() != learn::Phase::Asking || answered) return;
  const learn::Question& q = study.current();
  if (q.type != learn::QType::TrueFalse) return;
  lastCorrect = saysTrue == q.candidateTrue;
  study.grade(lastCorrect);
  pay();
  answered = true;
  requestUpdate();
}

void LearnActivity::flip() {
  if (study.phase() != learn::Phase::Asking || answered || study.current().type != learn::QType::Flip) return;
  flipped = true;
  interactionsReady = false;
  requestUpdate();
}

void LearnActivity::selfGrade(const bool gotIt) {
  if (study.phase() != learn::Phase::Asking || answered || !flipped) return;
  lastCorrect = gotIt;
  study.grade(gotIt);
  pay();
  answered = true;
  requestUpdate();
}

void LearnActivity::submitTyped() {
  const learn::Question& q = study.current();
  const std::string& answer = study.answerOf(q.card, q.dir);
  // An OK with nothing typed is a slip, not an answer: it must not cost a point.
  if (learn::trimName(typed).empty()) return;
  if (retyping) {
    if (learn::gradeTyped(typed, answer, settings.smartGrading)) {
      retyping = false;
      interactionsReady = false;
    }
    requestUpdate();
    return;
  }
  lastCorrect = learn::gradeTyped(typed, answer, settings.smartGrading);
  showSpelling = lastCorrect && settings.smartGrading && learn::accentsDiffer(typed, answer);
  study.grade(lastCorrect);
  pay();
  answered = true;
  if (!lastCorrect && settings.retype) {
    // I WAS RIGHT comes first when it is offered; otherwise straight to typing.
    if (study.canOverride()) {
      retypeNext = true;
    } else {
      retyping = true;
      typed.clear();
    }
  }
  interactionsReady = false;
  requestUpdate();
}

void LearnActivity::pay() {
  const learn::Answered& a = study.lastAnswered();
  if (!a.valid) return;
  wallet::Wallet& w = wallet_;
  if (!walletstore::load(w)) return;
  const int32_t today = walletstore::today();
  if (a.override) {
    wallet::recordOverride(w, today);
  } else {
    wallet::Answer kind = wallet::Answer::Choice;
    switch (a.type) {
      case learn::QType::Flip:
        kind = wallet::Answer::Flip;
        break;
      case learn::QType::Choice:
        kind = wallet::Answer::Choice;
        break;
      case learn::QType::TrueFalse:
        kind = wallet::Answer::TrueFalse;
        break;
      case learn::QType::Written:
        kind = wallet::Answer::Written;
        break;
    }
    wallet::recordAnswer(w, kind, a.correct, today);
  }
  walletstore::save(w);
}

void LearnActivity::overrideMiss() {
  if (!answered || lastCorrect || !study.canOverride()) return;
  study.overrideLast();
  pay();
  lastCorrect = true;
  showSpelling = false;
  retypeNext = false;
  retyping = false;
  interactionsReady = false;
  requestUpdate();
}

void LearnActivity::advance() {
  if (study.phase() == learn::Phase::RoundDone) {
    nextRound();
    return;
  }
  if (!answered || retyping) return;
  if (retypeNext) {
    retypeNext = false;
    retyping = true;
    typed.clear();
    show(View::Study);
    return;
  }
  study.next();
  resetQuestion();
  saveStudy();
  show(View::Study);
}

void LearnActivity::nextRound() {
  study.startNextRound();
  resetQuestion();
  saveStudy();
  show(View::Study);
}

void LearnActivity::leaveStudy() {
  saveStudy();
  show(View::Deck);
}

// --- Cards -----------------------------------------------------------------------------

void LearnActivity::openEditor(const int index) {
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

bool LearnActivity::editorDirty() const { return editTerm != originalTerm || editDefinition != originalDefinition; }

bool LearnActivity::nameDirty() const { return nameText != originalName; }

void LearnActivity::saveCard() {
  const learn::Card card{learn::trimName(editTerm), learn::trimName(editDefinition)};
  termMissing = card.term.empty();
  definitionMissing = card.definition.empty();
  if (termMissing || definitionMissing) {
    editFocus = termMissing ? 0 : 1;
    requestUpdate();
    return;
  }
  if (deck.readOnly) {
    LOG_ERR("LEARN", "Refusing to write read-only deck %s", deckName.c_str());
    return;
  }
  std::vector<learn::Card> next = deck.cards;
  int at = editIndex;
  if (at >= 0 && at < static_cast<int>(next.size())) {
    next[static_cast<size_t>(at)] = card;
  } else {
    next.push_back(card);
    at = static_cast<int>(next.size()) - 1;
  }
  if (!learnstore::saveDeck(deckName, next)) {
    LOG_ERR("LEARN", "Card not saved to %s", deckName.c_str());
    editError = "COULDN'T SAVE";
    requestUpdate();
    return;
  }
  deck.cards = std::move(next);
  rebuildPrints();
  reconcileProgress();
  cardsPage = at / learnui::kCardRowsPerPage;
  show(View::Cards);
}

void LearnActivity::deleteCardConfirmed() {
  if (deck.readOnly || editIndex < 0 || editIndex >= static_cast<int>(deck.cards.size())) {
    show(View::Cards);
    return;
  }
  std::vector<learn::Card> next = deck.cards;
  next.erase(next.begin() + editIndex);
  if (!learnstore::saveDeck(deckName, next)) {
    LOG_ERR("LEARN", "Card not deleted from %s", deckName.c_str());
    editError = "COULDN'T DELETE";
    show(View::Editor);
    return;
  }
  deck.cards = std::move(next);
  rebuildPrints();
  reconcileProgress();
  cardsPage = std::min(cardsPage, pagesFor(static_cast<int>(deck.cards.size()), learnui::kCardRowsPerPage) - 1);
  show(View::Cards);
}

// --- Input -----------------------------------------------------------------------------

void LearnActivity::ask(const Pending what, const std::string& question, const char* label) {
  pending = what;
  confirmReturn = view;
  confirmQuestion = question;
  confirmLabel = label;
  show(View::Confirm);
}

void LearnActivity::confirmed() {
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

void LearnActivity::back() {
  switch (view) {
    case View::DeckList:
      shelf::leave(renderer, mappedInput);
      return;
    case View::Deck:
      deckName.clear();
      refreshDeckList();
      show(View::DeckList);
      return;
    case View::Settings:
      show(View::Deck);
      return;
    case View::Study:
      leaveStudy();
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

void LearnActivity::turnPage(const int delta) {
  if (view == View::DeckList) {
    const int pages = pagesFor(static_cast<int>(decks.size()), learnui::kDeckRowsPerPage);
    const int next = std::max(0, std::min(pages - 1, deckPage + delta));
    if (next == deckPage) return;
    deckPage = next;
    countsDirty = true;
  } else if (view == View::Cards) {
    const int pages = pagesFor(static_cast<int>(deck.cards.size()), learnui::kCardRowsPerPage);
    const int next = std::max(0, std::min(pages - 1, cardsPage + delta));
    if (next == cardsPage) return;
    cardsPage = next;
  } else {
    return;
  }
  interactionsReady = false;
  requestUpdate();
}

void LearnActivity::routeAction(const int action, const int value) {
  switch (action) {
    case learnui::ActionOpenDeck:
      if (value >= 0 && value < static_cast<int>(decks.size())) openDeck(decks[static_cast<size_t>(value)]);
      return;
    case learnui::ActionNewDeck:
      if (!learnstore::folderError()) startNewDeck();
      return;
    case learnui::ActionPage:
      turnPage(value - (view == View::DeckList ? deckPage : cardsPage));
      return;
    case learnui::ActionStudy:
      startStudy();
      return;
    case learnui::ActionRestart:
      learnstore::deleteProgress(deckName);
      progress = learn::Progress{};
      hasProgress = false;
      startStudy();
      return;
    case learnui::ActionCards:
      show(View::Cards);
      return;
    case learnui::ActionSettings:
      settingsRefused = false;
      show(View::Settings);
      return;
    case learnui::ActionSetting:
      changeSetting(value);
      return;
    case learnui::ActionGoalStep:
      stepGoal(value);
      return;
    case learnui::ActionRename:
      startRename();
      return;
    case learnui::ActionDeleteDeck: {
      if (deck.readOnly) return;
      char question[96];
      snprintf(question, sizeof(question), "DELETE %s? %d CARDS", asciiUpper(deckName).c_str(),
               static_cast<int>(deck.cards.size()));
      ask(Pending::DeleteDeck, question, "DELETE");
      return;
    }
    case learnui::ActionOpenCard:
      openEditor(value);
      return;
    case learnui::ActionAddCard:
      openEditor(-1);
      return;
    case learnui::ActionFocusTerm:
    case learnui::ActionFocusDefinition:
      editFocus = action == learnui::ActionFocusTerm ? 0 : 1;
      requestUpdate();
      return;
    case learnui::ActionSave:
      saveCard();
      return;
    case learnui::ActionDeleteCard:
      ask(Pending::DeleteCard, "DELETE THIS CARD?", "DELETE");
      return;
    case learnui::ActionConfirm:
      confirmed();
      return;
    case learnui::ActionCancel:
      back();
      return;
    case learnui::ActionChoose:
      choose(value);
      return;
    case learnui::ActionTrue:
    case learnui::ActionFalse:
      answerTrueFalse(action == learnui::ActionTrue);
      return;
    case learnui::ActionFlip:
      flip();
      return;
    case learnui::ActionGotIt:
    case learnui::ActionStillLearning:
      selfGrade(action == learnui::ActionGotIt);
      return;
    case learnui::ActionOverride:
      overrideMiss();
      return;
    case learnui::ActionNext:
      advance();
      return;
    case learnui::ActionNextRound:
      nextRound();
      return;
    case learnui::ActionClosePeek:
      closePeek();
      return;
    case learnui::ActionAccents:
      accentsOpen = true;
      kb.page = learnkb::Page::Accents;
      kb.shifted = false;
      interactionsReady = false;
      requestUpdate();
      return;
    case learnui::ActionBackToDeck:
      if (view == View::Study) {
        leaveStudy();
      } else {
        show(View::Deck);
      }
      return;
    default:
      return;
  }
}

std::string* LearnActivity::focusedText(size_t& limit) {
  switch (view) {
    case View::Study: {
      if (study.phase() != learn::Phase::Asking) return nullptr;
      const learn::Question& q = study.current();
      limit = learn::typedLimit(study.answerOf(q.card, q.dir));
      return &typed;
    }
    case View::Editor:
      limit = editFocus == 0 ? learn::kMaxTermBytes : learn::kMaxDefinitionBytes;
      return editFocus == 0 ? &editTerm : &editDefinition;
    case View::Name:
      limit = learn::kMaxNameBytes;
      return &nameText;
    default:
      return nullptr;
  }
}

void LearnActivity::submitField() {
  if (view == View::Study) {
    submitTyped();
  } else if (view == View::Editor && editFocus == 0) {
    editFocus = 1;
    requestUpdate();
  } else if (view == View::Editor) {
    saveCard();
  } else if (view == View::Name) {
    submitName();
  }
}

void LearnActivity::handleKey(const int value) {
  // With a Bluetooth keyboard typing, the accent page's ABC key puts the page away again.
  if (value == learnkb::kKeyAccents && view == View::Study && keyboardPresence.active()) {
    accentsOpen = false;
    kb.page = learnkb::Page::Letters;
    interactionsReady = false;
    requestUpdate();
    return;
  }
  size_t limit = 0;
  std::string* text = focusedText(limit);
  if (!text) return;
  switch (learnkb::applyKey(kb, *text, value, limit)) {
    case learnkb::KeyResult::Submit:
      submitField();
      return;
    case learnkb::KeyResult::Ignored:
      return;
    case learnkb::KeyResult::Edited:
      if (view == View::Name) nameError.clear();
      requestUpdate();
      return;
    case learnkb::KeyResult::Relayout:
      requestUpdate();
      return;
  }
}

learn::KeyScreen LearnActivity::keyScreen() const {
  switch (view) {
    case View::Editor:
    case View::Name:
      return learn::KeyScreen::Text;
    case View::Study:
      break;
    default:
      return learn::KeyScreen::Browse;
  }
  if (peekOption >= 0) return learn::KeyScreen::Browse;
  if (study.phase() == learn::Phase::RoundDone) return learn::KeyScreen::Answered;
  if (study.phase() != learn::Phase::Asking) return learn::KeyScreen::Browse;
  const learn::Question& q = study.current();
  if (q.type == learn::QType::Written && (!answered || retyping)) return learn::KeyScreen::Text;
  if (answered) return learn::KeyScreen::Answered;
  switch (q.type) {
    case learn::QType::Choice:
      return learn::KeyScreen::Choice;
    case learn::QType::TrueFalse:
      return learn::KeyScreen::TrueFalse;
    case learn::QType::Flip:
      return flipped ? learn::KeyScreen::FlipBack : learn::KeyScreen::FlipFront;
    case learn::QType::Written:
      break;
  }
  return learn::KeyScreen::Answered;
}

bool LearnActivity::onTypedKey(const bleturner::TypedKey& key) {
  const hwkb::Press press = hwkb::pressFor(key);
  // Any letter shows a keyboard is typing, even one the screen in front ignores.
  if (!keyboardPresence.active()) {
    RenderLock lock;
    keyboardPresence.saw(press);
    if (keyboardPresence.active()) {
      interactionsReady = false;
      requestUpdate();
    }
  }
  const learn::KeyScreen screen = keyScreen();
  int optionCount = 0;
  if (screen == learn::KeyScreen::Choice) optionCount = study.current().optionCount;
  const learn::KeyCommand command = learn::keyCommand(screen, press, optionCount, keyboardPresence.active());
  if (command.intent == learn::KeyIntent::None) return false;
  if (command.intent == learn::KeyIntent::Back) {
    pressBack();
    return true;
  }
  if (command.intent == learn::KeyIntent::Confirm) {
    pressConfirm();
    return true;
  }
  RenderLock lock;
  switch (command.intent) {
    case learn::KeyIntent::Type:
    case learn::KeyIntent::Erase: {
      size_t limit = 0;
      std::string* text = focusedText(limit);
      if (text && hwkb::editText(press, *text, limit) == hwkb::Edit::Edited && view == View::Name) nameError.clear();
      break;
    }
    case learn::KeyIntent::Submit:
      submitField();
      break;
    case learn::KeyIntent::NextField:
      if (view == View::Editor) editFocus = 1 - editFocus;
      break;
    case learn::KeyIntent::Pick:
      choose(command.value);
      break;
    case learn::KeyIntent::True:
    case learn::KeyIntent::False:
      answerTrueFalse(command.intent == learn::KeyIntent::True);
      break;
    case learn::KeyIntent::Flip:
      flip();
      break;
    case learn::KeyIntent::GotIt:
    case learn::KeyIntent::StillLearning:
      selfGrade(command.intent == learn::KeyIntent::GotIt);
      break;
    default:
      break;
  }
  requestUpdate();
  return true;
}

bool LearnActivity::keyboardVisible() const {
  if (view == View::Editor || view == View::Name) return true;
  return view == View::Study && study.phase() == learn::Phase::Asking &&
         study.current().type == learn::QType::Written && (!answered || retyping) &&
         (!keyboardPresence.active() || accentsOpen);
}

void LearnActivity::pressBack() {
  if (view == View::DeckList) {
    shelf::leave(renderer, mappedInput);
    return;
  }
  RenderLock lock;
  if (peekOption >= 0) {
    closePeek();
    return;
  }
  back();
}

void LearnActivity::pressConfirm() {
  if (view != View::Study) return;
  RenderLock lock;
  if (peekOption >= 0) {
    closePeek();
  } else if (study.phase() == learn::Phase::Asking && study.current().type == learn::QType::Flip && !flipped) {
    flip();
  } else {
    advance();
  }
}

// Every change to what render() reads happens under RenderLock: the render
// task draws from these strings and the keyboard layout while the loop runs.
void LearnActivity::loop() {
  // The keyboard dropped its link (switched off, asleep): the on-screen keyboard comes back.
  if (keyboardPresence.active() && !hwkb::linked()) {
    RenderLock lock;
    keyboardPresence.update(false);
    accentsOpen = false;
    interactionsReady = false;
    requestUpdate();
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    pressBack();
    return;
  }
  if (view == View::Study && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    pressConfirm();
    return;
  }
  // A held answer is read, not picked. The SDK reports the hold while the
  // finger is still down; one it missed arrives below as a long tap.
  int holdX = 0;
  int holdY = 0;
  const bool choosing =
      view == View::Study && study.phase() == learn::Phase::Asking && study.current().type == learn::QType::Choice;
  if (choosing && peekOption < 0 && interactionsReady && mappedInput.wasScreenLongPress(holdX, holdY)) {
    fui::InputSnapshot hold;
    hold.touchReleased = true;
    hold.touchX = static_cast<int16_t>(holdX);
    hold.touchY = static_cast<int16_t>(holdY);
    const fui::ActionEvent held = interactions.route(hold);
    if (held.action == learnui::ActionChoose) {
      RenderLock lock;
      peek(static_cast<int>(held.value));
    }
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
        mappedInput.wasReleased(MappedInputManager::Button::PageBack) || swipe == MappedInputManager::SwipeDir::Down) {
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
    if (key.action == learnui::ActionKey) {
      RenderLock lock;
      handleKey(static_cast<int>(key.value));
      return;
    }
  }
  if (!interactionsReady) return;
  const fui::ActionEvent event = interactions.route(input);
  RenderLock lock;
  if (view == View::Study && peekOption >= 0) {
    closePeek();
    return;
  }
  if (view == View::Study && event.action == learnui::ActionChoose && mappedInput.tapWasHeldLong()) {
    peek(static_cast<int>(event.value));
    return;
  }
  routeAction(static_cast<int>(event.action), static_cast<int>(event.value));
}

// --- Drawing ---------------------------------------------------------------------------

void LearnActivity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, learnFaces());
  learnui::FitLadder ladder;
  ladder.fonts = kCardLadder;
  ladder.count = static_cast<int>(sizeof(kCardLadder) / sizeof(kCardLadder[0]));
  ladder.restore = learnFaces().body;
  ladder.binder = learnui::FontBinder{&target, &bindBody};
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions);
  toybox::Screen screen(frame);
  const bool keyboard = keyboardVisible();
  const int16_t keyboardTop =
      keyboard ? static_cast<int16_t>(toybox::searchKeyboardRect(renderer, learnkb::layoutFor(kb)).y) : 0;

  switch (view) {
    case View::DeckList: {
      learnui::DeckListModel model;
      model.page = deckPage;
      model.pageCount = pagesFor(static_cast<int>(decks.size()), learnui::kDeckRowsPerPage);
      model.firstIndex = deckPage * learnui::kDeckRowsPerPage;
      model.notice = deckNotice;
      model.canCreate = !learnstore::folderError();
      for (int i = model.firstIndex; i < static_cast<int>(decks.size()) && model.rowCount < learnui::kDeckRowsPerPage;
           ++i) {
        model.rows[model.rowCount++] = {decks[static_cast<size_t>(i)].c_str(),
                                        deckCounts[static_cast<size_t>(i)].c_str()};
      }
      learnui::buildDeckList(screen, model);
      break;
    }
    case View::Deck: {
      learnui::DeckModel model;
      model.name = deckName.c_str();
      model.total = static_cast<int>(prints.size());
      model.learned = hasProgress ? learn::learnedCount(prints, progress, settings) : 0;
      model.hasProgress = hasProgress && (!progress.cards.empty() || !progress.left.empty() || progress.answered > 0);
      model.complete = model.total > 0 && model.learned == model.total;
      model.readOnly = deck.readOnly;
      model.answered = progress.answered;
      model.right = progress.right;
      learnui::buildDeck(screen, model);
      break;
    }
    case View::Settings: {
      learnui::SettingsModel model;
      model.settings = settings;
      model.deckName = deckName.c_str();
      model.refused = settingsRefused;
      learnui::buildSettings(screen, model);
      break;
    }
    case View::Study: {
      learnui::StudyModel model;
      model.learned = study.learned();
      model.total = study.total();
      model.roundNumber = study.roundNumber();
      // A right answer finishes its card at once, so while its verdict is up
      // the card on screen is the last one done, not the next.
      model.roundPos = answered && lastCorrect ? study.roundDone() : study.roundPosition();
      model.roundSize = study.roundSize();
      model.streak = study.streak();
      model.mcGoal = settings.mcGoal;
      model.writtenGoal = settings.writtenGoal;
      switch (study.phase()) {
        case learn::Phase::RoundDone: {
          const learn::RoundSummary summary = study.summary();
          model.view = learnui::View::Recap;
          model.firstTry = summary.firstTry;
          model.roundSize = summary.size;
          model.recapCount = std::min(static_cast<int>(summary.cards.size()), learnui::kMaxRecapRows);
          for (int i = 0; i < model.recapCount; ++i) {
            const int card = summary.cards[static_cast<size_t>(i)];
            const learn::CardState& state = study.state(card);
            learnui::RecapRow& row = model.recap[i];
            row.text = study.answerOf(card, learn::Direction::AnswerTerm).c_str();
            row.mc = state.mc;
            row.written = state.written;
            row.learnedNow = summary.learnedNow[static_cast<size_t>(i)];
            row.learned = state.learned && !row.learnedNow;
          }
          break;
        }
        case learn::Phase::DeckDone:
          model.view = learnui::View::Finish;
          model.answeredCount = study.answered();
          model.right = study.right();
          model.rounds = study.rounds();
          model.bestStreak = study.bestStreak();
          break;
        case learn::Phase::Asking: {
          const learn::Question& q = study.current();
          const bool term = q.dir == learn::Direction::AnswerTerm;
          model.prompt = study.promptOf(q.card, q.dir).c_str();
          model.answer = study.answerOf(q.card, q.dir).c_str();
          model.answered = answered;
          model.correct = lastCorrect;
          model.showSpelling = showSpelling;
          if (peekOption >= 0 && peekOption < q.optionCount) {
            model.peek = study.answerOf(q.options[peekOption], q.dir).c_str();
          }
          switch (q.type) {
            case learn::QType::Choice:
              model.view = learnui::View::Choice;
              model.asking = term ? "PICK THE TERM" : "PICK THE DEFINITION";
              model.optionCount = q.optionCount;
              model.correctOption = q.correctOption;
              model.chosen = chosen;
              for (int i = 0; i < q.optionCount; ++i) model.options[i] = study.answerOf(q.options[i], q.dir).c_str();
              break;
            case learn::QType::Written:
              model.view = learnui::View::Written;
              model.asking = term ? "TYPE THE TERM" : "TYPE THE DEFINITION";
              model.typed = typed.c_str();
              model.retyping = retyping;
              model.canOverride = answered && !lastCorrect && study.canOverride();
              model.nextLabel = retypeNext ? "RE-TYPE" : "NEXT";
              model.keyboardTop = keyboardTop;
              model.accentKey = keyboardPresence.active() && !keyboard;
              break;
            case learn::QType::TrueFalse:
              model.view = learnui::View::TrueFalse;
              model.candidate = study.answerOf(q.candidate, q.dir).c_str();
              model.candidateTrue = q.candidateTrue;
              break;
            case learn::QType::Flip:
              model.view = learnui::View::Flip;
              model.flipped = flipped || answered;
              break;
          }
          break;
        }
      }
      learnui::buildStudy(screen, model, ladder);
      break;
    }
    case View::Cards: {
      learnui::CardListModel model;
      model.title = deckName.c_str();
      model.total = static_cast<int>(deck.cards.size());
      model.readOnly = deck.readOnly;
      model.page = cardsPage;
      model.pageCount = pagesFor(model.total, learnui::kCardRowsPerPage);
      model.firstIndex = cardsPage * learnui::kCardRowsPerPage;
      char counts[learnui::kCardRowsPerPage][24] = {};
      std::unordered_map<uint64_t, learn::CardState> states;
      if (hasProgress) {
        states.reserve(progress.cards.size());
        for (const auto& entry : progress.cards) states.emplace(entry.first, entry.second);
      }
      for (int i = model.firstIndex; i < model.total && model.rowCount < learnui::kCardRowsPerPage; ++i) {
        const learn::Card& card = deck.cards[static_cast<size_t>(i)];
        const auto it = states.find(learn::fingerprint(card));
        learn::CardState state = it == states.end() ? learn::CardState{} : it->second;
        learn::relearn(state, settings);
        countsText(counts[model.rowCount], sizeof(counts[0]), state, settings);
        model.rows[model.rowCount] = {card.term.c_str(), card.definition.c_str(), counts[model.rowCount]};
        ++model.rowCount;
      }
      learnui::buildCardList(screen, model);
      break;
    }
    case View::Editor: {
      learnui::EditorModel model;
      model.isNew = editIndex < 0;
      model.term = editTerm.c_str();
      model.definition = editDefinition.c_str();
      model.focus = editFocus;
      model.termMissing = termMissing;
      model.definitionMissing = definitionMissing;
      model.error = editError;
      model.keyboardTop = keyboardTop;
      learnui::buildEditor(screen, model);
      break;
    }
    case View::Name: {
      learnui::NameModel model;
      model.title = renaming ? "RENAME" : "NEW DECK";
      model.name = nameText.c_str();
      model.error = nameError.c_str();
      model.keyboardTop = keyboardTop;
      learnui::buildName(screen, model);
      break;
    }
    case View::Confirm: {
      learnui::ConfirmModel model;
      model.question = confirmQuestion.c_str();
      model.confirmLabel = confirmLabel;
      learnui::buildConfirm(screen, model);
      break;
    }
  }
  interactionsReady = true;
  toybox::reportOverflow(interactions, "Learn");
  if (keyboard) {
    toybox::drawSearchKeyboard(renderer, learnkb::layoutFor(kb), kb.page == learnkb::Page::Symbols, learnui::ActionKey,
                               keyboardTable);
  }
  renderer.displayBuffer();
}
