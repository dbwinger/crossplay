#include "WalletStore.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>
#include <ctime>
#include <string>

#include "../clock/ClockZone.h"

namespace walletstore {
namespace {

constexpr int kFirstPlausibleYear = 2026;

}  // namespace

bool writeAtomic(const char* module, const char* path, const char* data, const size_t len) {
  const std::string tmp = std::string(path) + ".tmp";
  {
    HalFile file;
    if (!Storage.openFileForWrite(module, tmp.c_str(), file)) {
      LOG_ERR(module, "Cannot open %s for writing", tmp.c_str());
      return false;
    }
    if (file.write(data, len) != len) {
      LOG_ERR(module, "Short write to %s", tmp.c_str());
      file.close();
      Storage.remove(tmp.c_str());
      return false;
    }
  }
  if (!Storage.replaceFile(tmp.c_str(), path)) {
    LOG_ERR(module, "Cannot replace %s", path);
    return false;
  }
  return true;
}

bool recoverTmp(const char* module, const char* path) {
  if (Storage.exists(path)) return false;
  const std::string tmp = std::string(path) + ".tmp";
  if (!Storage.exists(tmp.c_str())) return false;
  if (!Storage.rename(tmp.c_str(), path)) {
    LOG_ERR(module, "Cannot recover %s", tmp.c_str());
    return false;
  }
  LOG_INF(module, "Recovered %s from a replace cut short", path);
  return true;
}

bool load(wallet::Wallet& out) {
  out = wallet::Wallet{};
  recoverTmp("WALLET", kPath);
  if (!Storage.exists(kPath)) return true;
  auto buf = makeUniqueNoThrow<char[]>(wallet::kMaxFileBytes + 1);
  if (!buf) {
    LOG_ERR("WALLET", "OOM: %u bytes", static_cast<unsigned>(wallet::kMaxFileBytes + 1));
    return false;
  }
  const size_t n = Storage.readFileToBuffer(kPath, buf.get(), wallet::kMaxFileBytes + 1);
  if (n == 0) {
    LOG_ERR("WALLET", "Cannot read %s", kPath);
    return false;
  }
  const wallet::Read read = wallet::parse(buf.get(), n, out);
  if (read == wallet::Read::Ok) return true;
  if (read == wallet::Read::Damaged) {
    LOG_ERR("WALLET", "%s read damaged (%u bytes); not saved over", kPath, static_cast<unsigned>(n));
    return false;
  }
  const std::string bad = std::string(kPath) + ".bad";
  if (Storage.exists(bad.c_str())) Storage.remove(bad.c_str());
  if (!Storage.rename(kPath, bad.c_str())) LOG_ERR("WALLET", "Cannot set %s aside", kPath);
  LOG_ERR("WALLET", "%s is not a wallet (%u bytes); kept as %s", kPath, static_cast<unsigned>(n), bad.c_str());
  out = wallet::Wallet{};
  return true;
}

bool save(const wallet::Wallet& w) {
  if (!wallet::writable(w)) {
    LOG_ERR("WALLET", "Version %d is newer than %d; not written", w.version, wallet::kVersion);
    return false;
  }
  auto buf = makeUniqueNoThrow<char[]>(wallet::kMaxFileBytes);
  if (!buf) {
    LOG_ERR("WALLET", "OOM: %u bytes", static_cast<unsigned>(wallet::kMaxFileBytes));
    return false;
  }
  const size_t n = wallet::write(w, buf.get(), wallet::kMaxFileBytes);
  if (n == 0) {
    LOG_ERR("WALLET", "Wallet does not fit %u bytes", static_cast<unsigned>(wallet::kMaxFileBytes));
    return false;
  }
  Storage.ensureDirectoryExists("/.crosspoint");
  return writeAtomic("WALLET", kPath, buf.get(), n);
}

int32_t today() {
  char zone[64];
  clockzone::currentZone(zone, sizeof(zone));
  struct tm local {};
  if (!clockzone::toLocal(static_cast<int64_t>(time(nullptr)), zone, local)) return -1;
  if (local.tm_year + 1900 < kFirstPlausibleYear) return -1;
  return wallet::dayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

}  // namespace walletstore
