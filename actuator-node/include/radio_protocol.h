#pragma once
#include <stddef.h>
#include <stdint.h>
#include "logic.h"

namespace actuator {
// Explicit byte format, independent of C++ struct padding / enum layout.
// [F, A, version=1, type=1, nodeId low, nodeId high, command=1..3, reserved=0]
constexpr size_t kRadioPacketSize = 8;
inline bool decodeRadioCommand(const uint8_t* data, size_t size,
                               uint16_t nodeId, Command& command) {
    if (!data || size != kRadioPacketSize || data[0] != 'F' || data[1] != 'A' ||
        data[2] != 1 || data[3] != 1 || data[7] != 0 ||
        (uint16_t(data[4]) | uint16_t(data[5]) << 8) != nodeId) return false;
    switch (data[6]) {
        case 1: command = Command::Alarm; return true;
        case 2: command = Command::Reset; return true;
        case 3: command = Command::Status; return true;
        default: return false;
    }
}
}  // namespace actuator
