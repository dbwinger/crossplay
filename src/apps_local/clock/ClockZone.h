#pragma once

// Civil time in a named zone, through newlib's (or glibc's) own POSIX TZ
// engine, so daylight saving is the C library's to get right.
//
// The C library knows one zone at a time, the TZ environment variable, and
// HalClock owns it: it holds the device's zone. A call for any other zone
// swaps TZ in, converts, and puts the device's back before returning, under a
// lock, so two callers never interleave their swaps. A call for the zone that
// is already set swaps nothing, which keeps alarms (always the device's own
// zone) off the swap path entirely.
//
// Freestanding: host-tests/clock drives it against the host's C library.

#include <cstddef>
#include <cstdint>
#include <ctime>

namespace clockzone {

// `utc` as local civil time in `posixTz` (nullptr or "" is UTC).
bool toLocal(int64_t utc, const char* posixTz, struct tm& out);

// The zone TZ holds when no swap is in progress (the device's, as HalClock set
// it), copied under the swap lock so a swap on another task is never seen.
void currentZone(char* out, size_t size);

// The UTC instant of `local` in `posixTz`, as mktime reads it: `tm_isdst`
// is honored as given, so -1 lets the library choose.
int64_t fromLocal(const struct tm& local, const char* posixTz);

}  // namespace clockzone
