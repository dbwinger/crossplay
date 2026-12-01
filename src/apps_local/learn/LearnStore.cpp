#include "LearnStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cctype>

namespace learnstore {
namespace {

constexpr const char* kDir = "/learn";
// Where v2 kept its decks; moved to kDir whole on the first v3 start.
constexpr const char* kOldDir = "/quiz";
constexpr const char* kProgressDir = "/learn/.progress";
constexpr const char* kResumePath = "/learn/.progress/resume";
constexpr const char* kSettingsDir = "/learn/.settings";
constexpr size_t kMaxSettingsBytes = 1024;
constexpr const char* kDeckExt = ".tsv";
constexpr const char* kTmpExt = ".tsv.tmp";
constexpr int kMaxDecks = 200;
constexpr size_t kMaxProgressBytes = 64 * 1024;

std::string deckPath(const std::string& name) { return std::string(kDir) + "/" + name + kDeckExt; }
std::string progressPath(const std::string& name) { return std::string(kProgressDir) + "/" + name + ".json"; }
std::string settingsPath(const std::string& name) { return std::string(kSettingsDir) + "/" + name + ".json"; }

bool endsWith(const std::string& s, const char* suffix) {
  const size_t n = std::char_traits<char>::length(suffix);
  return s.size() > n && s.compare(s.size() - n, n, suffix) == 0;
}

std::string lowered(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool writeWhole(const std::string& path, const std::string& content) {
  const std::string tmp = path + ".tmp";
  {
    HalFile file;
    if (!Storage.openFileForWrite("LEARN", tmp, file)) {
      LOG_ERR("LEARN", "Cannot open %s for writing", tmp.c_str());
      return false;
    }
    if (file.write(content.data(), content.size()) != content.size()) {
      LOG_ERR("LEARN", "Short write to %s", tmp.c_str());
      file.close();
      Storage.remove(tmp.c_str());
      return false;
    }
  }
  if (!Storage.replaceFile(tmp.c_str(), path.c_str())) {
    LOG_ERR("LEARN", "Cannot replace %s", path.c_str());
    return false;
  }
  return true;
}

void ensureFolders() {
  Storage.ensureDirectoryExists(kDir);
  Storage.ensureDirectoryExists(kProgressDir);
  Storage.ensureDirectoryExists(kSettingsDir);
}

// One letter per question type in saved files: c, w, t, f.
constexpr char kTypeLetters[learn::kQTypes + 1] = "cwtf";

bool typeFromLetter(const std::string& s, learn::QType& out) {
  if (s.size() != 1) return false;
  for (int i = 0; i < learn::kQTypes; ++i) {
    if (s[0] == kTypeLetters[i]) {
      out = static_cast<learn::QType>(i);
      return true;
    }
  }
  return false;
}

void moveIfPresent(const std::string& from, const std::string& to) {
  if (Storage.exists(from.c_str())) Storage.rename(from.c_str(), to.c_str());
}

void removeIfPresent(const std::string& path) {
  if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
}

std::vector<uint64_t> printsFrom(JsonArrayConst array) {
  std::vector<uint64_t> out;
  out.reserve(array.size());
  for (JsonVariantConst v : array) {
    uint64_t print = 0;
    if (learn::parseFingerprintHex(v.as<std::string>(), print)) out.push_back(print);
  }
  return out;
}

void addPrints(JsonArray array, const std::vector<uint64_t>& prints) {
  for (const uint64_t p : prints) array.add(learn::fingerprintHex(p));
}

bool oldDecksLeft_ = false;
bool folderError_ = false;

bool holdsDecks(const char* dir) {
  if (!Storage.exists(dir)) return false;
  for (const String& entry : Storage.listFiles(dir, kMaxDecks * 2 + 16)) {
    const std::string file(entry.c_str());
    if (!file.empty() && file.front() != '.' && endsWith(file, kDeckExt)) return true;
  }
  return false;
}

}  // namespace

bool oldDecksLeft() { return oldDecksLeft_; }
bool folderError() { return folderError_; }

std::vector<std::string> listDecks() {
  folderError_ = false;
  const bool learnExists = Storage.exists(kDir);
  const learn::FolderPlan plan = learn::planFolder(learnExists, Storage.exists(kOldDir));
  oldDecksLeft_ = learn::showOldDecksNotice(learnExists, learnExists && holdsDecks(kOldDir));
  if (plan == learn::FolderPlan::MoveQuiz) {
    if (!Storage.rename(kOldDir, kDir)) {
      LOG_ERR("LEARN", "Cannot move %s to %s", kOldDir, kDir);
      folderError_ = true;
      return {};
    }
    LOG_INF("LEARN", "Moved %s to %s", kOldDir, kDir);
  }
  // The sample deck is for a card that has never held decks at all, not for a
  // folder the owner has emptied: they deleted Capitals on purpose.
  const bool firstRun = plan == learn::FolderPlan::Seed;
  ensureFolders();
  std::vector<std::string> names;
  names.reserve(32);
  const std::vector<String> files = Storage.listFiles(kDir, kMaxDecks * 2 + 16);
  for (const String& entry : files) {
    const std::string file(entry.c_str());
    if (file.empty() || file.front() == '.') continue;
    if (endsWith(file, kTmpExt)) {
      const std::string name = file.substr(0, file.size() - std::char_traits<char>::length(kTmpExt));
      if (!Storage.exists(deckPath(name).c_str())) {
        const std::string tmp = std::string(kDir) + "/" + file;
        if (Storage.rename(tmp.c_str(), deckPath(name).c_str())) {
          LOG_INF("LEARN", "Recovered %s from its .tmp", name.c_str());
          names.push_back(name);
        }
      }
      continue;
    }
    if (endsWith(file, kDeckExt)) names.push_back(file.substr(0, file.size() - std::char_traits<char>::length(kDeckExt)));
  }
  if (firstRun && names.empty() && !deckExists("Capitals")) {
    if (saveDeck("Capitals", learn::sampleDeck())) names.push_back("Capitals");
  }
  std::sort(names.begin(), names.end(),
            [](const std::string& a, const std::string& b) { return lowered(a) < lowered(b); });
  names.erase(std::unique(names.begin(), names.end()), names.end());
  if (names.size() > static_cast<size_t>(kMaxDecks)) names.resize(kMaxDecks);
  return names;
}

LoadedDeck loadDeck(const std::string& name) {
  LoadedDeck deck;
  const std::string path = deckPath(name);
  HalFile probe;
  if (!Storage.openFileForRead("LEARN", path, probe)) {
    LOG_ERR("LEARN", "Cannot open %s", path.c_str());
    deck.readOnly = true;
    return deck;
  }
  const size_t size = probe.fileSize();
  probe.close();
  if (size == 0) return deck;

  std::string text;
  if (!Storage.readFileToString("LEARN", path, learn::kMaxDeckBytes, text)) {
    LOG_ERR("LEARN", "Cannot read %s whole (%u bytes); read-only", path.c_str(), static_cast<unsigned>(size));
    deck.readOnly = true;
    return deck;
  }
  learn::ParsedDeck parsed = learn::parseDeck(text);
  deck.cards = std::move(parsed.cards);
  if (parsed.truncated) {
    LOG_ERR("LEARN", "%s has more than %u cards; read-only", path.c_str(), static_cast<unsigned>(learn::kMaxCards));
    deck.readOnly = true;
  }
  // Text with no tab-separated line at all (a comma-separated export, say) is
  // not a deck to add to: the first save would replace the whole file.
  if (deck.cards.empty()) {
    LOG_ERR("LEARN", "%s has no term<TAB>definition lines; read-only", path.c_str());
    deck.readOnly = true;
  }
  return deck;
}

bool saveDeck(const std::string& name, const std::vector<learn::Card>& cards) {
  ensureFolders();
  return writeWhole(deckPath(name), learn::serializeDeck(cards));
}

bool loadProgress(const std::string& name, const learn::Settings& settings, learn::Progress& out) {
  out = learn::Progress{};
  const std::string path = progressPath(name);
  if (!Storage.exists(path.c_str())) return false;
  std::string text;
  if (!Storage.readFileToString("LEARN", path, kMaxProgressBytes, text)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, text) != DeserializationError::Ok) {
    LOG_ERR("LEARN", "Ignoring unreadable progress %s", path.c_str());
    return false;
  }
  const int version = doc["v"].as<int>();
  if (version == 1) {
    out = learn::migrateV1(printsFrom(doc["learned"].as<JsonArrayConst>()), doc["answered"].as<int>(),
                           doc["right"].as<int>(), settings);
    LOG_INF("LEARN", "Migrated v1 progress for %s", name.c_str());
    return true;
  }
  if (version != 2) {
    LOG_ERR("LEARN", "Ignoring progress %s of version %d", path.c_str(), version);
    return false;
  }
  learn::Progress p;
  JsonObjectConst cards = doc["cards"].as<JsonObjectConst>();
  p.cards.reserve(cards.size());
  for (JsonPairConst entry : cards) {
    uint64_t print = 0;
    JsonArrayConst counts = entry.value().as<JsonArrayConst>();
    if (!learn::parseFingerprintHex(entry.key().c_str(), print) || counts.size() < 3) continue;
    const auto clamp = [](const int v) { return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v)); };
    learn::CardState c;
    c.mc = clamp(counts[0].as<int>());
    c.written = clamp(counts[1].as<int>());
    c.learned = counts[2].as<int>() != 0;
    p.cards.emplace_back(print, c);
  }
  JsonObjectConst round = doc["round"].as<JsonObjectConst>();
  p.roundNumber = round["n"].as<int>();
  p.roundCards = printsFrom(round["cards"].as<JsonArrayConst>());
  p.roundMissed = printsFrom(round["missed"].as<JsonArrayConst>());
  p.roundLearned = printsFrom(round["learned"].as<JsonArrayConst>());
  JsonArrayConst left = round["left"].as<JsonArrayConst>();
  p.left.reserve(left.size());
  for (JsonVariantConst v : left) {
    JsonArrayConst q = v.as<JsonArrayConst>();
    learn::Pending pending;
    const std::string dir = q[2].as<std::string>();
    if (q.size() != 3 || !learn::parseFingerprintHex(q[0].as<std::string>(), pending.print) ||
        !typeFromLetter(q[1].as<std::string>(), pending.type) || (dir != "t" && dir != "d")) {
      continue;
    }
    pending.dir = dir == "d" ? learn::Direction::AnswerDefinition : learn::Direction::AnswerTerm;
    p.left.push_back(pending);
  }
  JsonObjectConst stats = doc["stats"].as<JsonObjectConst>();
  p.rounds = stats["rounds"].as<int>();
  p.answered = stats["answered"].as<int>();
  p.right = stats["right"].as<int>();
  p.streak = stats["streak"].as<int>();
  p.bestStreak = stats["bestStreak"].as<int>();
  p.cursor = doc["cursor"].as<uint32_t>();
  p.orderSeed = doc["orderSeed"].as<uint32_t>();
  out = std::move(p);
  return true;
}

bool saveProgress(const std::string& name, const learn::Progress& progress) {
  ensureFolders();
  JsonDocument doc;
  doc["v"] = 2;
  JsonObject cards = doc["cards"].to<JsonObject>();
  for (const auto& entry : progress.cards) {
    JsonArray counts = cards[learn::fingerprintHex(entry.first)].to<JsonArray>();
    counts.add(entry.second.mc);
    counts.add(entry.second.written);
    counts.add(entry.second.learned ? 1 : 0);
  }
  JsonObject round = doc["round"].to<JsonObject>();
  round["n"] = progress.roundNumber;
  addPrints(round["cards"].to<JsonArray>(), progress.roundCards);
  addPrints(round["missed"].to<JsonArray>(), progress.roundMissed);
  addPrints(round["learned"].to<JsonArray>(), progress.roundLearned);
  JsonArray left = round["left"].to<JsonArray>();
  for (const learn::Pending& q : progress.left) {
    JsonArray entry = left.add<JsonArray>();
    entry.add(learn::fingerprintHex(q.print));
    entry.add(std::string(1, kTypeLetters[static_cast<int>(q.type)]));
    entry.add(q.dir == learn::Direction::AnswerDefinition ? "d" : "t");
  }
  JsonObject stats = doc["stats"].to<JsonObject>();
  stats["rounds"] = progress.rounds;
  stats["answered"] = progress.answered;
  stats["right"] = progress.right;
  stats["streak"] = progress.streak;
  stats["bestStreak"] = progress.bestStreak;
  doc["cursor"] = progress.cursor;
  doc["orderSeed"] = progress.orderSeed;
  std::string text;
  serializeJson(doc, text);
  return writeWhole(progressPath(name), text);
}

bool loadSettings(const std::string& name, learn::Settings& out) {
  out = learn::Settings{};
  const std::string path = settingsPath(name);
  if (!Storage.exists(path.c_str())) return false;
  std::string text;
  if (!Storage.readFileToString("LEARN", path, kMaxSettingsBytes, text)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, text) != DeserializationError::Ok || doc["v"].as<int>() != 1) {
    LOG_ERR("LEARN", "Ignoring unreadable settings %s", path.c_str());
    return false;
  }
  learn::Settings s;
  for (bool& t : s.types) t = false;
  for (JsonVariantConst v : doc["types"].as<JsonArrayConst>()) {
    learn::QType t;
    if (typeFromLetter(v.as<std::string>(), t)) s.types[static_cast<int>(t)] = true;
  }
  const std::string answer = doc["answer"].as<std::string>();
  s.answerWith = answer == "d" ? learn::AnswerWith::Definition
                 : answer == "b" ? learn::AnswerWith::Both
                                 : learn::AnswerWith::Term;
  s.roundLength = doc["round"] | s.roundLength;
  s.shuffle = doc["shuffle"] | s.shuffle;
  s.smartGrading = doc["smart"] | s.smartGrading;
  s.retype = doc["retype"] | s.retype;
  s.allowOverride = doc["override"] | s.allowOverride;
  s.mcGoal = doc["mcGoal"] | s.mcGoal;
  s.writtenGoal = doc["writtenGoal"] | s.writtenGoal;
  out = learn::sanitized(s);
  return true;
}

bool saveSettings(const std::string& name, const learn::Settings& settings) {
  ensureFolders();
  JsonDocument doc;
  doc["v"] = 1;
  JsonArray types = doc["types"].to<JsonArray>();
  for (int i = 0; i < learn::kQTypes; ++i) {
    // A std::string, not a char array: ArduinoJson keeps an array by
    // reference, as if it were a literal.
    if (settings.types[i]) types.add(std::string(1, kTypeLetters[i]));
  }
  doc["answer"] = settings.answerWith == learn::AnswerWith::Definition ? "d"
                  : settings.answerWith == learn::AnswerWith::Both     ? "b"
                                                                        : "t";
  doc["round"] = settings.roundLength;
  doc["shuffle"] = settings.shuffle;
  doc["smart"] = settings.smartGrading;
  doc["retype"] = settings.retype;
  doc["override"] = settings.allowOverride;
  doc["mcGoal"] = settings.mcGoal;
  doc["writtenGoal"] = settings.writtenGoal;
  std::string text;
  serializeJson(doc, text);
  return writeWhole(settingsPath(name), text);
}

void deleteProgress(const std::string& name) { removeIfPresent(progressPath(name)); }

bool deckExists(const std::string& name) {
  return Storage.exists(deckPath(name).c_str()) || Storage.exists((deckPath(name) + ".tmp").c_str());
}

bool renameDeck(const std::string& from, const std::string& to) {
  // FAT refuses a rename onto a name that differs only in case (the target
  // "exists"), so a case-only change goes through a name of its own first.
  if (lowered(from) == lowered(to) && from != to) {
    const std::string step = from + ".renaming";
    if (!Storage.rename(deckPath(from).c_str(), deckPath(step).c_str())) {
      LOG_ERR("LEARN", "Cannot rename deck %s", from.c_str());
      return false;
    }
    moveIfPresent(progressPath(from), progressPath(step));
    moveIfPresent(settingsPath(from), settingsPath(step));
    return renameDeck(step, to);
  }
  if (!Storage.rename(deckPath(from).c_str(), deckPath(to).c_str())) {
    LOG_ERR("LEARN", "Cannot rename deck %s to %s", from.c_str(), to.c_str());
    return false;
  }
  moveIfPresent(progressPath(from), progressPath(to));
  moveIfPresent(settingsPath(from), settingsPath(to));
  return true;
}

bool deleteDeck(const std::string& name) {
  // The deck first: if it cannot go, its progress and settings stay with it.
  if (!Storage.remove(deckPath(name).c_str())) {
    LOG_ERR("LEARN", "Cannot delete deck %s", name.c_str());
    return false;
  }
  deleteProgress(name);
  removeIfPresent(settingsPath(name));
  return true;
}

void setResumeDeck(const std::string& name) {
  ensureFolders();
  writeWhole(kResumePath, name);
}

std::string takeResumeDeck() {
  if (!Storage.exists(kResumePath)) return "";
  std::string name;
  Storage.readFileToString("LEARN", kResumePath, learn::kMaxNameBytes + 1, name);
  Storage.remove(kResumePath);
  return name;
}

}  // namespace learnstore
