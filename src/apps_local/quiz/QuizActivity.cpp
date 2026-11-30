#include "QuizActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>

#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "QuizScreens.h"

namespace fui = freeink::ui;

namespace {

constexpr const char* kDeckPath = "/quiz/deck.tsv";
constexpr size_t kMaxTyped = 64;

// Jersey for the device's own words, the reading serif for the cards'.
toybox::Faces quizFaces() { return toybox::Faces{toybox::kButtonFontId, toybox::kReadingFontId, toybox::kDisplayFontId}; }

}  // namespace

std::unique_ptr<Activity> QuizActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<QuizActivity>(renderer, mappedInput);
}

void QuizActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  loadDeck();
  restart();
  requestUpdate();
}

void QuizActivity::loadDeck() {
  std::string text;
  if (Storage.exists(kDeckPath) && Storage.readFileToString("QUIZ", kDeckPath, quiz::kMaxDeckBytes, text)) {
    cards = quiz::parseDeck(text).cards;
  }
  if (cards.size() < 2) {
    LOG_INF("QUIZ", "No usable deck at %s; using the sample deck", kDeckPath);
    cards = quiz::sampleDeck();
  }
  LOG_INF("QUIZ", "Deck has %d cards", static_cast<int>(cards.size()));
}

void QuizActivity::restart() {
  std::vector<uint64_t> prints;
  prints.reserve(cards.size());
  for (const quiz::Card& card : cards) prints.push_back(quiz::fingerprint(card));
  session.restore(prints, {}, static_cast<uint32_t>(millis()) * 2654435761u + 1u);
  answered = false;
  chosen = -1;
  typed.clear();
}

bool QuizActivity::keyboardShown() const {
  return !session.finished() && session.current().mode == quiz::Mode::Written && !answered;
}

const fui::KeyboardLayout& QuizActivity::keyboardLayout() const {
  return fui::builtinKeyboardLayout(fui::KeyboardLayoutId::QwertyEn, shifted, symbols, true, false);
}

void QuizActivity::choose(const int option) {
  const quiz::Question& q = session.current();
  if (answered || q.mode != quiz::Mode::Choice || option < 0 || option >= q.optionCount) return;
  chosen = option;
  // By text, not by card: a deck can give two cards the same term.
  lastCorrect = quiz::answersMatch(cards[static_cast<size_t>(q.options[option])].term,
                                   cards[static_cast<size_t>(q.card)].term);
  session.grade(lastCorrect);
  answered = true;
  requestUpdate();
}

void QuizActivity::submitTyped() {
  const quiz::Question& q = session.current();
  lastCorrect = quiz::answersMatch(typed, cards[static_cast<size_t>(q.card)].term);
  session.grade(lastCorrect);
  answered = true;
  requestUpdate();
}

void QuizActivity::advance() {
  if (!answered) return;
  session.next();
  answered = false;
  chosen = -1;
  typed.clear();
  shifted = false;
  symbols = false;
  requestUpdate();
}

void QuizActivity::handleKey(const int value) {
  switch (value) {
    case fui::QWERTY_KEY_SHIFT:
      shifted = !shifted;
      break;
    case fui::QWERTY_KEY_MODE:
      symbols = !symbols;
      shifted = false;
      break;
    case fui::QWERTY_KEY_LANG:
      return;
    case fui::QWERTY_KEY_ENTER:
      submitTyped();
      return;
    case fui::QWERTY_KEY_BACKSPACE:
      if (typed.empty()) return;
      typed.pop_back();
      break;
    default: {
      const char* out = fui::keyboardOutputFor(keyboardLayout(), static_cast<int16_t>(value));
      if (!out || typed.size() + strlen(out) > kMaxTyped) return;
      typed += out;
      if (shifted && !symbols) shifted = false;
      break;
    }
  }
  requestUpdate();
}

void QuizActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    shelf::leave(renderer, mappedInput);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (session.finished()) {
      restart();
      requestUpdate();
    } else {
      advance();
    }
    return;
  }

  int tapX = 0;
  int tapY = 0;
  if (!mappedInput.wasScreenTapped(tapX, tapY)) return;
  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);

  if (keyboardShown()) {
    const fui::ActionEvent key = keyboardTable.routePublished(input);
    if (key.action == quizui::ActionKey) {
      handleKey(static_cast<int>(key.value));
      return;
    }
  }
  if (!interactionsReady) return;
  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case quizui::ActionChoose:
      choose(event.value);
      break;
    case quizui::ActionNext:
      advance();
      break;
    case quizui::ActionAgain:
      restart();
      requestUpdate();
      break;
    default:
      break;
  }
}

void QuizActivity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, quizFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions);
  toybox::Screen screen(frame);

  quizui::QuizModel model;
  model.learned = session.learned();
  model.total = session.total();
  model.answeredCount = session.answered();
  model.answeredRight = session.answeredRight();
  if (session.finished()) {
    model.view = quizui::View::Done;
  } else {
    const quiz::Question& q = session.current();
    const quiz::Card& card = cards[static_cast<size_t>(q.card)];
    model.view = q.mode == quiz::Mode::Choice ? quizui::View::Choice : quizui::View::Written;
    model.prompt = card.definition.c_str();
    model.answer = card.term.c_str();
    model.optionCount = q.optionCount;
    model.correctOption = q.correctOption;
    for (int i = 0; i < q.optionCount; ++i) {
      model.options[i] = cards[static_cast<size_t>(q.options[i])].term.c_str();
    }
    model.answered = answered;
    model.correct = lastCorrect;
    model.chosen = chosen;
    model.typed = typed.c_str();
    if (keyboardShown()) model.keyboardTop = toybox::searchKeyboardRect(renderer, keyboardLayout()).y;
  }
  quizui::buildQuiz(screen, model);
  interactionsReady = true;
  toybox::reportOverflow(interactions, "Quiz");

  if (keyboardShown()) {
    toybox::drawSearchKeyboard(renderer, keyboardLayout(), symbols, quizui::ActionKey, keyboardTable);
  }
  renderer.displayBuffer();
}
