#pragma once
#include <stdint.h>

namespace actuator {
// Units are microseconds: each servo can have a different calibrated travel.
struct ServoConfig {
    int pin;
    uint8_t channel;
    uint16_t closedUs;
    uint16_t openUs;
    uint16_t stepUs;  // Maximum travel per controller period; no blocking delay.
};

inline uint16_t approachPulse(uint16_t current, uint16_t target, uint16_t step) {
    if (current < target) return target - current <= step ? target : current + step;
    return current - target <= step ? target : current - step;
}

inline uint32_t servoDuty(uint16_t pulseUs, uint32_t frequency, uint8_t bits) {
    return uint64_t(pulseUs) * frequency * ((1UL << bits) - 1) / 1000000UL;
}
}  // namespace actuator
