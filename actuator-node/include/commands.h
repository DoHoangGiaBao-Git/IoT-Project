#pragma once
#include "logic.h"

namespace actuator {
// Task context only; never call from an ISR.
// true = queued; false = invalid command, not initialized, or queue full.
// Transport adapters must validate incoming messages before submitting.
bool submitCommand(Command command);
}  // namespace actuator
