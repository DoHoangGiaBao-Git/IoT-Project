#pragma once
#include <Arduino.h>
#include "config.h"
#include "logic.h"

namespace actuator {
// Small reusable SG90 driver. Only the controller task calls move().
class Sg90 {
public:
    explicit Sg90(ServoConfig config) : config_(config), pulseUs_(config.closedUs) {}
    bool begin() {
        if (ledcSetup(config_.channel, config::kServoHz, config::kServoResolution) == 0)
            return false;
        ledcAttachPin(config_.pin, config_.channel);
        ready_ = true;
        writePulse();
        return true;
    }
    void move(bool open) {
        if (!ready_) return;
        const uint16_t target = open ? config_.openUs : config_.closedUs;
        const uint16_t next = approachPulse(pulseUs_, target, config_.stepUs);
        if (next != pulseUs_) { pulseUs_ = next; writePulse(); }
    }
private:
    void writePulse() {
        ledcWrite(config_.channel, servoDuty(pulseUs_, config::kServoHz, config::kServoResolution));
    }
    ServoConfig config_;
    uint16_t pulseUs_;
    bool ready_ = false;
};

class Outputs {
public:
    bool begin() {
        if (!config::kSprinklerUsesServo)
            output(config::kSprinkler, false, config::kSprinklerActiveHigh);
        output(config::kWarningLed, false);
        output(config::kBuzzer, false);
        output(config::kBatteryLed, false);
        output(config::kSprinklerLed, false);
        output(config::kBatterySelect, false, config::kBatterySelectActiveHigh);
        if (!door_.begin() || !window_.begin()) return false;
        if (config::kSprinklerUsesServo && !sprinkler_.begin()) return false;
        if (config::kPassiveBuzzer) {
            if (ledcSetup(config::kBuzzerChannel, config::kBuzzerHz, 10) == 0) return false;
            ledcAttachPin(config::kBuzzer, config::kBuzzerChannel);
            ledcWrite(config::kBuzzerChannel, 0);
        }
        apply(State{}, millis());
        return true;
    }

    // Controller task is the sole runtime owner of every actuator output.
    void apply(const State& state, uint32_t now) {
        if (!initialized_ || state.alarm != lastAlarm_) {
            alarmStartedAt_ = now;
            if (!config::kSprinklerUsesServo)
                write(config::kSprinkler, state.alarm, config::kSprinklerActiveHigh);
            write(config::kSprinklerLed, state.alarm);
            lastAlarm_ = state.alarm;
        }
        door_.move(state.alarm);
        window_.move(state.alarm);
        if (config::kSprinklerUsesServo) sprinkler_.move(state.alarm);
        write(config::kBatterySelect, state.powerFailed, config::kBatterySelectActiveHigh);
        write(config::kBatteryLed, state.powerFailed);
        const bool warn = state.alarm &&
            uint32_t(now - alarmStartedAt_) % config::kWarningPeriodMs < config::kWarningOnMs;
        if (!initialized_ || warn != warning_) {
            write(config::kWarningLed, warn);
            if (config::kPassiveBuzzer) ledcWrite(config::kBuzzerChannel, warn ? 512 : 0);
            else write(config::kBuzzer, warn);
            warning_ = warn;
        }
        initialized_ = true;
    }
private:
    static void write(int pin, bool active, bool activeHigh = true) {
        if (pin >= 0) digitalWrite(pin, active == activeHigh ? HIGH : LOW);
    }
    static void output(int pin, bool active, bool activeHigh = true) {
        if (pin < 0) return;
        write(pin, active, activeHigh);
        pinMode(pin, OUTPUT);
    }
    Sg90 door_{config::kDoorServo};
    Sg90 window_{config::kWindowServo};
    Sg90 sprinkler_{config::kSprinklerServo};
    bool initialized_ = false;
    bool lastAlarm_ = false;
    bool warning_ = false;
    uint32_t alarmStartedAt_ = 0;
};
}  // namespace actuator
