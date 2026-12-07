#pragma once

// The simulator ignores lib/hal (platformio.sim.ini: lib_ignore = hal) and its
// own package has no buzzer header. The fork's is inert under
// CROSSPOINT_EMULATED, so use it as it is rather than keep a copy that drifts.
#include "../lib/hal/HalBuzzer.h"
