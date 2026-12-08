#include "ClockZone.h"

#include <cstdlib>
#include <cstring>
#include <mutex>

namespace clockzone {
namespace {

std::mutex swapLock;

const char* orUtc(const char* tz) { return (tz && *tz) ? tz : "UTC0"; }

// Holds TZ at `wanted` for its lifetime and restores what was there before,
// including "not set at all".
class ZoneScope {
 public:
  explicit ZoneScope(const char* wanted) : lock(swapLock) {
    const char* current = getenv("TZ");
    if (current && std::strcmp(current, wanted) == 0) return;
    hadPrevious = current != nullptr;
    if (hadPrevious) {
      std::strncpy(previous, current, sizeof(previous) - 1);
      previous[sizeof(previous) - 1] = '\0';
    }
    setenv("TZ", wanted, 1);
    tzset();
    swapped = true;
  }

  ~ZoneScope() {
    if (!swapped) return;
    if (hadPrevious) {
      setenv("TZ", previous, 1);
    } else {
      unsetenv("TZ");
    }
    tzset();
  }

  ZoneScope(const ZoneScope&) = delete;
  ZoneScope& operator=(const ZoneScope&) = delete;

 private:
  std::lock_guard<std::mutex> lock;
  char previous[64] = {};
  bool hadPrevious = false;
  bool swapped = false;
};

}  // namespace

void currentZone(char* out, const size_t size) {
  std::lock_guard<std::mutex> lock(swapLock);
  const char* tz = getenv("TZ");
  std::strncpy(out, (tz && *tz) ? tz : "UTC0", size - 1);
  out[size - 1] = '\0';
}

bool toLocal(const int64_t utc, const char* posixTz, struct tm& out) {
  ZoneScope scope(orUtc(posixTz));
  const time_t t = static_cast<time_t>(utc);
  return localtime_r(&t, &out) != nullptr;
}

int64_t fromLocal(const struct tm& local, const char* posixTz) {
  ZoneScope scope(orUtc(posixTz));
  struct tm copy = local;
  return static_cast<int64_t>(mktime(&copy));
}

}  // namespace clockzone
