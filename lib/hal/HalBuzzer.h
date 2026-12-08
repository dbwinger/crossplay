#pragma once

#include <BoardConfig.h>

#include <cstdint>

#if FREEINK_CAP_BUZZER && !CROSSPOINT_EMULATED
#include <Buzzer.h>
#endif

// The board's tone buzzer, for the Clock app's rings. Inert where the board
// has none, and in the simulator, which has no speaker to drive; present()
// says which.
class HalBuzzer {
 public:
  static bool begin() {
#if FREEINK_CAP_BUZZER && !CROSSPOINT_EMULATED
    return buzzer().present() || buzzer().begin();
#else
    return false;
#endif
  }

  static bool present() {
#if FREEINK_CAP_BUZZER && !CROSSPOINT_EMULATED
    return buzzer().present();
#else
    return false;
#endif
  }

  // A continuous tone at `hz` until off(). Callers time the pattern.
  static void toneOn(uint32_t hz) {
#if FREEINK_CAP_BUZZER && !CROSSPOINT_EMULATED
    if (begin()) buzzer().tone(hz, 0);
#else
    (void)hz;
#endif
  }

  static void off() {
#if FREEINK_CAP_BUZZER && !CROSSPOINT_EMULATED
    if (buzzer().present()) buzzer().noTone();
#endif
  }

 private:
#if FREEINK_CAP_BUZZER && !CROSSPOINT_EMULATED
  static freeink::Buzzer& buzzer() {
    static freeink::Buzzer instance;
    return instance;
  }
#endif
};
