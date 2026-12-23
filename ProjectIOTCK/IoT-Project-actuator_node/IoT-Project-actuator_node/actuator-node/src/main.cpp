#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "commands.h"
#include "config.h"
#include "logic.h"
#include "outputs.h"
#include "protocol.h"
#include "radio.h"
#ifdef ACTUATOR_SELF_TEST
#include "self_test.h"
#endif

namespace actuator {
namespace {
QueueHandle_t inputQueue = nullptr;
QueueHandle_t commandQueue = nullptr;
QueueHandle_t reportQueue = nullptr;
Outputs outputs;
constexpr unsigned kCommandQueueLength = 16;
enum class ReportKind : uint8_t { Status, AlarmAccepted, ResetAccepted, ResetBlocked };
struct Report { ReportKind kind; State state; };

void report(ReportKind kind, const State& state) {
    const Report message{kind, state};
    // Diagnostic logs may be dropped under flooding; control never waits for UART.
    xQueueSend(reportQueue, &message, 0);
}

void printStatus(const State& state) {
    Serial.printf("STATUS alarm=%s sprinkler=%s door=%s window=%s power=%s battery_control=%s\n",
                  state.alarm ? "ON" : "OFF", state.alarm ? "ON" : "OFF",
                  state.alarm ? "OPEN" : "CLOSED", state.alarm ? "OPEN" : "CLOSED",
                  state.powerFailed ? "BATTERY_REQUESTED" : "MAINS",
                  config::kBatterySelect < 0 ? "HARDWARE_REQUIRED" : "GPIO");
}

void inputTask(void*) {
    DebouncedInput alarm, reset, power;
    InputSnapshot snapshot;
    TickType_t lastWake = xTaskGetTickCount();
    for (;;) {
        const uint32_t now = millis();
        if (alarm.update(digitalRead(config::kAlarmButton) == LOW, now, config::kDebounceMs)
            && alarm.active()) ++snapshot.alarmPresses;
        if (reset.update(digitalRead(config::kResetButton) == LOW, now, config::kDebounceMs)
            && reset.active()) ++snapshot.resetPresses;
        power.update(digitalRead(config::kPowerFail) == LOW, now, config::kDebounceMs);
        snapshot.alarmHeld = alarm.active();
        snapshot.powerFailed = power.active();
        // Counters retain short presses when an older snapshot is overwritten.
        xQueueOverwrite(inputQueue, &snapshot);
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(config::kInputPeriodMs));
    }
}

void communicationTask(void*) {
    beginRadio();
    CommandParser parser;
    TickType_t lastWake = xTaskGetTickCount();
    for (;;) {
        // Bound network and serial work. Neither transport owns actuator state.
        for (unsigned n = 0; n < 32; ++n) {
            Report message{};
            if (xQueueReceive(reportQueue, &message, 0) != pdTRUE) break;
            // Moi bao cao (thay doi, ket qua lenh, heartbeat 5 s) cung duoc gui ve central.
            sendRadioStatus(message.state);
            switch (message.kind) {
                case ReportKind::Status: printStatus(message.state); break;
                case ReportKind::AlarmAccepted: Serial.println("OK ALARM"); break;
                case ReportKind::ResetAccepted: Serial.println("OK RESET"); break;
                case ReportKind::ResetBlocked: Serial.println("ERR RESET: local alarm active"); break;
            }
        }
        for (unsigned n = 0; n < 8; ++n) {
            Command command{};
            if (!receiveRadioCommand(command)) break;
            if (!submitCommand(command)) Serial.println("ERR BUSY: radio command rejected");
        }
        for (unsigned n = 0; n < 64 && Serial.available() > 0; ++n) {
            Command command{};
            const ParseResult result = parser.feed(static_cast<char>(Serial.read()), command);
            if (result == ParseResult::Ready) {
                if (!submitCommand(command))
                    Serial.println("ERR BUSY: command rejected; retry");
            } else if (result == ParseResult::Invalid) {
                Serial.println("ERR COMMAND: use ALARM, RESET, STATUS (max 31 bytes)");
            }
        }
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(config::kCommunicationPeriodMs));
    }
}

void controlTask(void*) {
    State state;
    InputSnapshot previous;
    uint32_t lastStatusAt = millis();
    TickType_t lastWake = xTaskGetTickCount();
    for (;;) {
        const State before = state;
        InputSnapshot next;
        bool newLocalAlarm = false;
        if (xQueueReceive(inputQueue, &next, 0) == pdTRUE) {
            newLocalAlarm = next.alarmPresses != previous.alarmPresses;
            applyInputs(state, next, previous);
            previous = next;
        }
        for (unsigned n = 0; n < kCommandQueueLength; ++n) {
            Command command{};
            if (xQueueReceive(commandQueue, &command, 0) != pdTRUE) break;
            if (command == Command::Status) { report(ReportKind::Status, state); continue; }
            const bool blocked = command == Command::Reset && (previous.alarmHeld || newLocalAlarm);
            applyCommand(state, command, previous.alarmHeld || newLocalAlarm);
            report(blocked ? ReportKind::ResetBlocked : command == Command::Alarm ?
                   ReportKind::AlarmAccepted : ReportKind::ResetAccepted, state);
        }
        outputs.apply(state, millis());
        const uint32_t now = millis();
        if (state.alarm != before.alarm || state.powerFailed != before.powerFailed ||
            uint32_t(now - lastStatusAt) >= config::kHeartbeatMs) {
            report(ReportKind::Status, state);
            lastStatusAt = now;
        }
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(config::kControlPeriodMs));
    }
}

[[noreturn]] void startupFailure(const char* reason) {
    Serial.printf("FATAL %s: emergency outputs requested; restart manually\n", reason);
    State emergency;
    emergency.alarm = true;
    // No automatic reboot: restarting clears the volatile alarm latch.
    for (;;) {
        emergency.powerFailed = digitalRead(config::kPowerFail) == LOW;
        outputs.apply(emergency, millis());
        delay(config::kControlPeriodMs);
    }
}
}  // namespace

bool submitCommand(Command command) {
    if (command != Command::Alarm && command != Command::Reset && command != Command::Status)
        return false;
    return commandQueue && xQueueSend(commandQueue, &command, 0) == pdTRUE;
}

void begin() {
    Serial.begin(115200);
    pinMode(config::kAlarmButton, INPUT_PULLUP);
    pinMode(config::kResetButton, INPUT_PULLUP);
    pinMode(config::kPowerFail, INPUT_PULLUP);
#ifdef ACTUATOR_SELF_TEST
    delay(1500);
    runSelfTests();
    for (;;) delay(1000);
#endif
    if (!outputs.begin()) startupFailure("PWM_INIT");
    inputQueue = xQueueCreate(1, sizeof(InputSnapshot));
    commandQueue = xQueueCreate(kCommandQueueLength, sizeof(Command));
    reportQueue = xQueueCreate(32, sizeof(Report));
    if (!inputQueue || !commandQueue || !reportQueue) startupFailure("QUEUE_ALLOC");
    // Input task never touches actuator outputs; controller is started last.
    if (xTaskCreate(inputTask, "act-input", 3072, nullptr, 1, nullptr) != pdPASS)
        startupFailure("INPUT_TASK");
    if (xTaskCreate(communicationTask, "act-comm", 4096, nullptr, 1, nullptr) != pdPASS)
        startupFailure("COMM_TASK");
    if (xTaskCreate(controlTask, "act-control", 4096, nullptr, 2, nullptr) != pdPASS)
        startupFailure("CONTROL_TASK");
    Serial.println("READY actuator ESP32-C3 | ALARM / RESET / STATUS | 115200 baud");
}
}  // namespace actuator

// Arduino framework entry points used directly by PlatformIO.
void setup() {
    actuator::begin();
}

void loop() {
    vTaskDelete(nullptr);
}
