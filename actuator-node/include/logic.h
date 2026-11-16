#pragma once
#include <stdint.h>

namespace actuator {
enum class Command : uint8_t { Alarm, Reset, Status };
struct State {
    bool alarm = false;
    bool powerFailed = false;
};

// Pure logic: reusable without Arduino or FreeRTOS.
inline void applyCommand(State& state, Command command, bool alarmButtonHeld) {
    if (command == Command::Alarm || alarmButtonHeld) state.alarm = true;
    else if (command == Command::Reset) state.alarm = false;
}

class DebouncedInput {
public:
    // Held inputs at boot are also debounced from an initially inactive state.
    bool update(bool active, uint32_t now, uint32_t debounceMs) {
        if (active != candidate_) {
            candidate_ = active;
            changedAt_ = now;
        }
        if (candidate_ != stable_ && uint32_t(now - changedAt_) >= debounceMs) {
            stable_ = candidate_;
            return true;
        }
        return false;
    }
    bool active() const { return stable_; }
private:
    bool candidate_ = false;
    bool stable_ = false;
    uint32_t changedAt_ = 0;
};

struct InputSnapshot {
    bool alarmHeld = false;
    bool powerFailed = false;
    uint32_t alarmPresses = 0;
    uint32_t resetPresses = 0;
};
inline void applyInputs(State& state, const InputSnapshot& next, const InputSnapshot& previous) {
    state.powerFailed = next.powerFailed;
    // Alarm wins if both buttons arrive in the same controller cycle.
    if (next.alarmHeld || next.alarmPresses != previous.alarmPresses) state.alarm = true;
    else if (next.resetPresses != previous.resetPresses) state.alarm = false;
}
}  // namespace actuator
