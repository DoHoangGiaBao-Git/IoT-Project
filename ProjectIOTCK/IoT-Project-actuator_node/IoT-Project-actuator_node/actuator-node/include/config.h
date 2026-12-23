#pragma once
#include <stdint.h>
#include "motion.h"

namespace actuator {
namespace config {
// ESP32-C3-DevKitM-1: reserve flash, strapping, native USB and UART0 pins.
constexpr int kAlarmButton = 0;
constexpr int kResetButton = 1;
constexpr int kPowerFail = 3;  // LOW = mains absent; INPUT_PULLUP.
constexpr int kSprinkler = 4;
constexpr int kExitDoor = 5;
constexpr int kWindow = 6;
constexpr int kBuzzer = 7;
constexpr int kWarningLed = 10;
// -1 = not fitted. External power mux must transfer power independently.
constexpr int kBatterySelect = -1;
constexpr int kBatteryLed = -1;
constexpr int kSprinklerLed = -1;
constexpr bool kSprinklerActiveHigh = true;
// SG90 valve in the model. false = relay/pump driver on kSprinkler instead.
constexpr bool kSprinklerUsesServo = true;
constexpr bool kBatterySelectActiveHigh = true;
// true = coi thu dong KY-006 (chan S), phat xung PWM kBuzzerHz. false = coi chu dong, HIGH = keu.
constexpr bool kPassiveBuzzer = true;
constexpr uint32_t kInputPeriodMs = 10;
constexpr uint32_t kControlPeriodMs = 20;
constexpr uint32_t kCommunicationPeriodMs = 10;
constexpr uint32_t kDebounceMs = 40;
constexpr uint32_t kWarningPeriodMs = 1200;
constexpr uint32_t kWarningOnMs = 700;
constexpr uint32_t kHeartbeatMs = 5000;
constexpr uint32_t kBuzzerHz = 2000;  // KY-006 keu to nhat quanh 2-2.5 kHz.
constexpr uint32_t kServoHz = 50;
constexpr uint8_t kServoResolution = 14;
// Conservative initial travel, roughly 90 degrees. Calibrate each SG90/linkage.
// 1000 -> 2000 us over 20 updates (~400 ms), not an angle feedback guarantee.
constexpr ServoConfig kDoorServo{kExitDoor, 0, 1000, 2000, 50};
constexpr ServoConfig kWindowServo{kWindow, 1, 1000, 2000, 50};
constexpr ServoConfig kSprinklerServo{kSprinkler, 2, 1000, 2000, 50};
// Channels 0/1 use timer 0, 2 uses timer 1. Buzzer 4 uses timer 2.
constexpr uint8_t kBuzzerChannel = 4;

constexpr bool kEnableEspNow = true;
constexpr uint8_t kWifiChannel = 6;  // Must match Central's Wi-Fi channel.
constexpr uint16_t kNodeId = 1;      // Unique for each actuator node.
// Replace with Central's station MAC. All-zero = radio left disabled.
constexpr uint8_t kCentralMac[6] = {0xD8, 0x3B, 0xDA, 0x26, 0x3C, 0x70};
constexpr int kPins[] = {kAlarmButton, kResetButton, kPowerFail, kSprinkler,
                        kExitDoor, kWindow, kBuzzer, kWarningLed,
                        kBatterySelect, kBatteryLed, kSprinklerLed};
constexpr bool validPins(unsigned i = 0, unsigned j = 0) {
    return i == sizeof(kPins) / sizeof(kPins[0]) ? true
        : j == i ? ((kPins[i] == -1 || (kPins[i] >= 0 && kPins[i] <= 10 &&
                      kPins[i] != 2 && kPins[i] != 8 && kPins[i] != 9)) && validPins(i + 1, 0))
        : ((kPins[i] < 0 || kPins[i] != kPins[j]) && validPins(i, j + 1));
}
static_assert(validPins(), "GPIO invalid, reserved, or assigned twice");
static_assert(kAlarmButton >= 0 && kResetButton >= 0 && kPowerFail >= 0 &&
              kSprinkler >= 0 && kExitDoor >= 0 && kWindow >= 0 &&
              kBuzzer >= 0 && kWarningLed >= 0, "Required GPIO cannot be disabled");
static_assert(kWarningOnMs > 0 && kWarningOnMs < kWarningPeriodMs, "Invalid siren timing");
constexpr bool validServo(ServoConfig servo) {
    return servo.closedUs >= 500 && servo.closedUs <= 2400 &&
           servo.openUs >= 500 && servo.openUs <= 2400 && servo.stepUs > 0;
}
static_assert(validServo(kDoorServo) && validServo(kWindowServo) &&
              validServo(kSprinklerServo), "Invalid SG90 pulse/step");
static_assert(kServoResolution == 14 && kServoHz == 50, "SG90 PWM must be 50 Hz / 14 bit");
static_assert(kWifiChannel >= 1 && kWifiChannel <= 13, "Invalid Wi-Fi channel");
static_assert(kNodeId > 0, "Node ID zero is reserved");
}  // namespace config
}  // namespace actuator
