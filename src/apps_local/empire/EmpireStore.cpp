#include "EmpireStore.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "EmpireMap.h"

namespace empirestore {
namespace {

using empire::Building;
using empire::City;
using empire::Type;

constexpr char kHeader[] = "EMPIRE ";
constexpr int kMaxFields = 6;

// Reads up to kMaxFields space-separated integers after a one-letter tag.
int numbers(const char* p, const char* end, int64_t (&out)[kMaxFields]) {
  int n = 0;
  while (p < end && n < kMaxFields) {
    if (*p != ' ') return -1;
    ++p;
    char tmp[24];
    size_t len = 0;
    while (p < end && *p != ' ' && len < sizeof(tmp) - 1) tmp[len++] = *p++;
    if (len == 0 || (p < end && *p != ' ')) return -1;
    tmp[len] = '\0';
    char* stop = nullptr;
    out[n++] = std::strtoll(tmp, &stop, 10);
    if (stop != tmp + len) return -1;
  }
  return p == end ? n : -1;
}

bool inRange(const int64_t v, const int64_t lo, const int64_t hi) { return v >= lo && v <= hi; }

void parseBuilding(City& c, const int64_t (&f)[kMaxFields]) {
  if (c.count >= empire::kMaxBuildings) return;
  if (!inRange(f[0], 0, empire::kTypes - 1) || !inRange(f[1], 0, 255) || !inRange(f[2], 0, empire::kMapW - 1) ||
      !inRange(f[3], 0, empire::kMapH - 1) || !inRange(f[4], 0, INT32_MAX) || !inRange(f[5], 0, 1)) {
    return;
  }
  const Type type = static_cast<Type>(f[0]);
  if (type == Type::Campfire && empire::count(c, Type::Campfire) > 0) return;
  if (!empire::fits(c, type, static_cast<int>(f[2]), static_cast<int>(f[3]))) return;
  Building& b = c.b[c.count++];
  b.type = type;
  b.kind = static_cast<uint8_t>(f[1]);
  b.x = static_cast<int16_t>(f[2]);
  b.y = static_cast<int16_t>(f[3]);
  b.studyDaysAtBuild = static_cast<int32_t>(f[4]);
  b.damaged = f[5] != 0;
}

void parseLine(City& c, const char* p, const char* end) {
  if (p >= end) return;
  const char tag = *p++;
  int64_t f[kMaxFields] = {};
  const int n = numbers(p, end, f);
  switch (tag) {
    case 'L':
      if (n == 1 && inRange(f[0], 0, empire::kLevels - 1)) c.highest = static_cast<empire::Level>(f[0]);
      break;
    case 'P':
      if (n == 2 && inRange(f[0], INT16_MIN, INT16_MAX) && inRange(f[1], INT16_MIN, INT16_MAX)) {
        c.panX = static_cast<int16_t>(f[0]);
        c.panY = static_cast<int16_t>(f[1]);
      }
      break;
    case 'E':
      if (n == 1 && inRange(f[0], -1, INT32_MAX)) c.lastEventDay = static_cast<int32_t>(f[0]);
      break;
    case 'D':
      if (n == 5 && inRange(f[0], 0, UINT16_MAX) && inRange(f[1], 0, UINT16_MAX) && inRange(f[2], 0, UINT16_MAX) &&
          inRange(f[3], 0, 255) && inRange(f[4], 0, 255)) {
        c.shopDraws = static_cast<uint16_t>(f[0]);
        c.restaurantDraws = static_cast<uint16_t>(f[1]);
        c.boatDraws = static_cast<uint16_t>(f[2]);
        c.shopsFound = static_cast<uint8_t>(f[3]);
        c.restaurantsFound = static_cast<uint8_t>(f[4]);
      }
      break;
    case 'A':
      if (n == 1 && inRange(f[0], 0, 255)) c.achievements = static_cast<uint8_t>(f[0]);
      break;
    case 'B':
      if (n == 6) parseBuilding(c, f);
      break;
    default:
      break;
  }
}

void restoreCampfire(City& c) {
  if (empire::count(c, Type::Campfire) > 0 || c.count >= empire::kMaxBuildings) return;
  for (int y = empire::kCampfireY; y >= 0; --y) {
    for (int x = empire::kCampfireX; x >= 0; --x) {
      if (!empire::fits(c, Type::Campfire, x, y)) continue;
      c.b[c.count++] = Building{Type::Campfire, 0, static_cast<int16_t>(x), static_cast<int16_t>(y), 0, false};
      return;
    }
  }
}

}  // namespace

bool parse(const char* text, const size_t len, City& out, int& version) {
  empire::startCamp(out);
  version = kVersion;
  const char* p = text;
  const char* end = text + len;
  const char* nl = static_cast<const char*>(std::memchr(p, '\n', len));
  const size_t headerLen = sizeof(kHeader) - 1;
  if (nl == nullptr || static_cast<size_t>(nl - p) <= headerLen || std::memcmp(p, kHeader, headerLen) != 0) {
    return false;
  }
  char* stop = nullptr;
  const long v = std::strtol(p + headerLen, &stop, 10);
  if (stop != nl || v < 1) return false;
  version = static_cast<int>(v);

  out.count = 0;
  p = nl + 1;
  while (p < end) {
    nl = static_cast<const char*>(std::memchr(p, '\n', static_cast<size_t>(end - p)));
    if (nl == nullptr) break;  // torn last line
    parseLine(out, p, nl);
    p = nl + 1;
  }
  restoreCampfire(out);
  return true;
}

size_t write(const City& c, char* buf, const size_t cap) {
  size_t used = 0;
  bool ok = true;
  const auto put = [&](const char* fmt, auto... args) {
    if (!ok) return;
    const int n = std::snprintf(buf + used, cap - used, fmt, args...);
    if (n < 0 || static_cast<size_t>(n) >= cap - used) {
      ok = false;
      return;
    }
    used += static_cast<size_t>(n);
  };
  put("EMPIRE %d\n", kVersion);
  put("L %d\n", static_cast<int>(c.highest));
  put("P %d %d\n", c.panX, c.panY);
  put("E %" PRId32 "\n", c.lastEventDay);
  put("D %u %u %u %u %u\n", c.shopDraws, c.restaurantDraws, c.boatDraws, c.shopsFound, c.restaurantsFound);
  put("A %u\n", c.achievements);
  for (int i = 0; i < c.count; ++i) {
    const Building& b = c.b[i];
    put("B %d %u %d %d %" PRId32 " %d\n", static_cast<int>(b.type), b.kind, b.x, b.y, b.studyDaysAtBuild,
        b.damaged ? 1 : 0);
  }
  return ok ? used : 0;
}

Load classify(const bool exists, const size_t bytesRead, const bool parsed, const int version) {
  if (!exists) return Load::Fresh;
  if (bytesRead == 0) return Load::Unreadable;
  if (!parsed) return Load::NotASave;
  return version > kVersion ? Load::Newer : Load::Loaded;
}

bool canChange(const Load load) { return load == Load::Fresh || load == Load::Loaded || load == Load::NotASave; }

}  // namespace empirestore
