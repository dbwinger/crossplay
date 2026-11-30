#include "QuizStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cctype>

namespace quizstore {
namespace {

constexpr const char* kDir = "/quiz";
constexpr const char* kProgressDir = "/quiz/.progress";
constexpr const char* kResumePath = "/quiz/.progress/resume";
constexpr const char* kDeckExt = ".tsv";
constexpr const char* kTmpExt = ".tsv.tmp";
constexpr int kMaxDecks = 200;
constexpr size_t kMaxProgressBytes = 64 * 1024;

std::string deckPath(const std::string& name) { return std::string(kDir) + "/" + name + kDeckExt; }
std::string progressPath(const std::string& name) { return std::string(kProgressDir) + "/" + name + ".json"; }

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
    if (!Storage.openFileForWrite("QUIZ", tmp, file)) {
      LOG_ERR("QUIZ", "Cannot open %s for writing", tmp.c_str());
      return false;
    }
    if (file.write(content.data(), content.size()) != content.size()) {
      LOG_ERR("QUIZ", "Short write to %s", tmp.c_str());
      file.close();
      Storage.remove(tmp.c_str());
      return false;
    }
  }
  if (!Storage.replaceFile(tmp.c_str(), path.c_str())) {
    LOG_ERR("QUIZ", "Cannot replace %s", path.c_str());
    return false;
  }
  return true;
}

void ensureFolders() {
  Storage.ensureDirectoryExists(kDir);
  Storage.ensureDirectoryExists(kProgressDir);
}

}  // namespace

std::vector<std::string> listDecks() {
  // The sample deck is for a card that has never held Quiz at all, not for a
  // folder the owner has emptied: they deleted Capitals on purpose.
  const bool firstRun = !Storage.exists(kDir);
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
          LOG_INF("QUIZ", "Recovered %s from its .tmp", name.c_str());
          names.push_back(name);
        }
      }
      continue;
    }
    if (endsWith(file, kDeckExt)) names.push_back(file.substr(0, file.size() - std::char_traits<char>::length(kDeckExt)));
  }
  if (firstRun && names.empty() && !deckExists("Capitals")) {
    if (saveDeck("Capitals", quiz::sampleDeck())) names.push_back("Capitals");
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
  if (!Storage.openFileForRead("QUIZ", path, probe)) {
    LOG_ERR("QUIZ", "Cannot open %s", path.c_str());
    deck.readOnly = true;
    return deck;
  }
  const size_t size = probe.fileSize();
  probe.close();
  if (size == 0) return deck;

  std::string text;
  if (!Storage.readFileToString("QUIZ", path, quiz::kMaxDeckBytes, text)) {
    LOG_ERR("QUIZ", "Cannot read %s whole (%u bytes); read-only", path.c_str(), static_cast<unsigned>(size));
    deck.readOnly = true;
    return deck;
  }
  quiz::ParsedDeck parsed = quiz::parseDeck(text);
  deck.cards = std::move(parsed.cards);
  if (parsed.truncated) {
    LOG_ERR("QUIZ", "%s has more than %u cards; read-only", path.c_str(), static_cast<unsigned>(quiz::kMaxCards));
    deck.readOnly = true;
  }
  // Text with no tab-separated line at all (a comma-separated export, say) is
  // not a deck to add to: the first save would replace the whole file.
  if (deck.cards.empty()) {
    LOG_ERR("QUIZ", "%s has no term<TAB>definition lines; read-only", path.c_str());
    deck.readOnly = true;
  }
  return deck;
}

bool saveDeck(const std::string& name, const std::vector<quiz::Card>& cards) {
  ensureFolders();
  return writeWhole(deckPath(name), quiz::serializeDeck(cards));
}

bool loadProgress(const std::string& name, quiz::Progress& out) {
  out = quiz::Progress{};
  const std::string path = progressPath(name);
  if (!Storage.exists(path.c_str())) return false;
  std::string text;
  if (!Storage.readFileToString("QUIZ", path, kMaxProgressBytes, text)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, text) != DeserializationError::Ok || doc["v"].as<int>() != 1) {
    LOG_ERR("QUIZ", "Ignoring unreadable progress %s", path.c_str());
    return false;
  }
  quiz::Progress p;
  for (JsonVariant v : doc["learned"].as<JsonArray>()) {
    uint64_t print = 0;
    if (quiz::parseFingerprintHex(v.as<std::string>(), print)) p.learned.push_back(print);
  }
  for (JsonVariant v : doc["queue"].as<JsonArray>()) {
    JsonArray pair = v.as<JsonArray>();
    uint64_t print = 0;
    const std::string mode = pair[1].as<std::string>();
    if (pair.size() != 2 || !quiz::parseFingerprintHex(pair[0].as<std::string>(), print)) continue;
    if (mode != "c" && mode != "w") continue;
    p.queue.emplace_back(print, mode == "w" ? quiz::Mode::Written : quiz::Mode::Choice);
  }
  p.answered = doc["answered"].as<int>();
  p.right = doc["right"].as<int>();
  out = std::move(p);
  return true;
}

bool saveProgress(const std::string& name, const quiz::Progress& progress) {
  ensureFolders();
  JsonDocument doc;
  doc["v"] = 1;
  JsonArray learned = doc["learned"].to<JsonArray>();
  for (const uint64_t p : progress.learned) learned.add(quiz::fingerprintHex(p));
  JsonArray queue = doc["queue"].to<JsonArray>();
  for (const auto& entry : progress.queue) {
    JsonArray pair = queue.add<JsonArray>();
    pair.add(quiz::fingerprintHex(entry.first));
    pair.add(entry.second == quiz::Mode::Written ? "w" : "c");
  }
  doc["answered"] = progress.answered;
  doc["right"] = progress.right;
  std::string text;
  serializeJson(doc, text);
  return writeWhole(progressPath(name), text);
}

void deleteProgress(const std::string& name) {
  const std::string path = progressPath(name);
  if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
}

bool deckExists(const std::string& name) {
  return Storage.exists(deckPath(name).c_str()) || Storage.exists((deckPath(name) + ".tmp").c_str());
}

bool renameDeck(const std::string& from, const std::string& to) {
  // FAT refuses a rename onto a name that differs only in case (the target
  // "exists"), so a case-only change goes through a name of its own first.
  if (lowered(from) == lowered(to) && from != to) {
    const std::string step = from + ".renaming";
    if (!Storage.rename(deckPath(from).c_str(), deckPath(step).c_str())) {
      LOG_ERR("QUIZ", "Cannot rename deck %s", from.c_str());
      return false;
    }
    const std::string oldProgress = progressPath(from);
    if (Storage.exists(oldProgress.c_str())) Storage.rename(oldProgress.c_str(), progressPath(step).c_str());
    return renameDeck(step, to);
  }
  if (!Storage.rename(deckPath(from).c_str(), deckPath(to).c_str())) {
    LOG_ERR("QUIZ", "Cannot rename deck %s to %s", from.c_str(), to.c_str());
    return false;
  }
  const std::string oldProgress = progressPath(from);
  if (Storage.exists(oldProgress.c_str())) Storage.rename(oldProgress.c_str(), progressPath(to).c_str());
  return true;
}

bool deleteDeck(const std::string& name) {
  deleteProgress(name);
  if (!Storage.remove(deckPath(name).c_str())) {
    LOG_ERR("QUIZ", "Cannot delete deck %s", name.c_str());
    return false;
  }
  return true;
}

void setResumeDeck(const std::string& name) {
  ensureFolders();
  writeWhole(kResumePath, name);
}

std::string takeResumeDeck() {
  if (!Storage.exists(kResumePath)) return "";
  std::string name;
  Storage.readFileToString("QUIZ", kResumePath, quiz::kMaxNameBytes + 1, name);
  Storage.remove(kResumePath);
  return name;
}

}  // namespace quizstore
