#pragma once
#include "logic.h"

namespace actuator {
// Startup only; optional network failure must not stop local alarm/power tasks.
bool beginRadio();
// Communication task only. No Serial, state mutation, or PWM in Wi-Fi callback.
bool receiveRadioCommand(Command& command);
// Communication task only. Gui ActuatorStatus ve central; false = radio tat hoac gui loi.
bool sendRadioStatus(const State& state);
}  // namespace actuator
