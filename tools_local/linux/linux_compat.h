#pragma once

// strlcpy/strlcat for the desktop simulator on glibc older than 2.38 (Ubuntu
// 22.04 / Pop!_OS 22.04 ship 2.35), which the firmware calls and macOS's libc
// has always had. Force-included into simulator builds only; see
// docs/linux-setup.md. A no-op everywhere else.

// Force-included ahead of every libc header, so __GLIBC__ is not defined yet without this.
#if defined(__linux__) && __has_include(<features.h>)
#include <features.h>
#endif

#if defined(__linux__) && defined(__GLIBC__) && !(__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 38))
#include <string.h>

static inline size_t strlcpy(char* dst, const char* src, size_t size) {
  const size_t len = strlen(src);
  if (size) {
    const size_t n = len >= size ? size - 1 : len;
    memcpy(dst, src, n);
    dst[n] = '\0';
  }
  return len;
}

static inline size_t strlcat(char* dst, const char* src, size_t size) {
  const size_t used = strnlen(dst, size);
  if (used == size) return size + strlen(src);
  return used + strlcpy(dst + used, src, size - used);
}
#endif
