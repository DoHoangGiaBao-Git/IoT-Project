#pragma once
#include "logic.h"
#include "protocol.h"
#include "motion.h"
#include "radio_protocol.h"

// Also usable from a host runner: no Arduino dependency in the tests themselves.
namespace actuator {
template <typename Check>
void checkLogic(Check check) {
    State state;
    check(!state.alarm && !state.powerFailed, "boot inactive");
    applyCommand(state, Command::Alarm, false);
    applyCommand(state, Command::Status, false);
    check(state.alarm, "alarm latched through status");
    applyCommand(state, Command::Reset, true);
    check(state.alarm, "held alarm blocks reset");
    applyCommand(state, Command::Reset, false);
    check(!state.alarm, "explicit reset");

    InputSnapshot previous, next;
    next.alarmPresses = 1;
    next.resetPresses = 1;
    next.powerFailed = true;
    applyInputs(state, next, previous);
    check(state.alarm && state.powerFailed, "simultaneous presses prioritize alarm");
    previous = next;
    next.powerFailed = false;
    applyInputs(state, next, previous);
    check(state.alarm && !state.powerFailed, "power return does not clear alarm");
    previous = next;
    next.resetPresses++;
    applyInputs(state, next, previous);
    check(!state.alarm, "new reset edge clears latch");
    previous = next;
    next.alarmPresses++;  // Released by the time controller receives snapshot.
    applyInputs(state, next, previous);
    check(state.alarm, "snapshot counter preserves short press");

    DebouncedInput input;
    check(!input.update(true, 10, 40), "debounce starts");
    check(!input.update(false, 20, 40), "bounce rejected");
    check(!input.update(true, 30, 40), "debounce restarts");
    check(!input.update(true, 69, 40), "not stable early");
    check(input.update(true, 70, 40) && input.active(), "stable press");
    check(!input.update(true, 90, 40), "no duplicate press");
    DebouncedInput rollover;
    rollover.update(true, 0xFFFFFFF0u, 40);
    check(!rollover.update(true, 0x10u, 40), "rollover before threshold");
    check(rollover.update(true, 0x18u, 40), "rollover threshold");

    CommandParser parser;
    Command command = Command::Status;
    const char* line = "  alarm \r\n";
    unsigned ready = 0;
    for (const char* p = line; *p; ++p)
        if (parser.feed(*p, command) == ParseResult::Ready) ++ready;
    check(ready == 1 && command == Command::Alarm, "case whitespace and CRLF");
    for (unsigned i = 0; i < 60; ++i) parser.feed('X', command);
    for (const char* p = "RESET"; *p; ++p) parser.feed(*p, command);
    check(parser.feed('\n', command) == ParseResult::Invalid, "overlong suffix rejected");
    for (const char* p = "RESET"; *p; ++p) parser.feed(*p, command);
    check(parser.feed('\n', command) == ParseResult::Ready && command == Command::Reset,
          "parser recovers after overflow");
    parser.feed('\0', command);
    check(parser.feed('\n', command) == ParseResult::Invalid, "embedded NUL rejected");
    check(parser.feed('\n', command) == ParseResult::None, "empty line ignored");
    for (const char* p = "INVALID"; *p; ++p) parser.feed(*p, command);
    check(parser.feed('\n', command) == ParseResult::Invalid, "unknown command rejected");

    check(approachPulse(1000, 2000, 50) == 1050, "servo opening is bounded");
    check(approachPulse(2000, 1000, 50) == 1950, "servo closes / reversed linkage");
    check(approachPulse(1980, 2000, 50) == 2000, "servo does not overshoot");
    check(approachPulse(1020, 1000, 50) == 1000, "servo does not undershoot");
    check(approachPulse(1500, 1500, 50) == 1500, "servo holds target");
    check(approachPulse(1050, 1000, 50) == 1000, "servo can reverse mid-travel");
    check(servoDuty(1000, 50, 14) == 819 && servoDuty(2000, 50, 14) == 1638,
          "SG90 1 / 2 ms pulses at 50 Hz");

    uint8_t packet[] = {'F', 'A', 1, 1, 0x34, 0x12, 1, 0};
    check(decodeRadioCommand(packet, sizeof(packet), 0x1234, command) && command == Command::Alarm,
          "radio alarm and little-endian node ID");
    packet[6] = 2;
    check(decodeRadioCommand(packet, sizeof(packet), 0x1234, command) && command == Command::Reset,
          "radio reset");
    packet[6] = 3;
    check(decodeRadioCommand(packet, sizeof(packet), 0x1234, command) && command == Command::Status,
          "radio status");
    check(!decodeRadioCommand(packet, sizeof(packet), 1, command), "wrong destination rejected");
    check(!decodeRadioCommand(packet, sizeof(packet) - 1, 0x1234, command), "short packet rejected");
    check(!decodeRadioCommand(nullptr, sizeof(packet), 0x1234, command), "null packet rejected");
    packet[6] = 4;
    check(!decodeRadioCommand(packet, sizeof(packet), 0x1234, command), "unknown radio command rejected");
    packet[6] = 1;
    packet[2] = 2;
    check(!decodeRadioCommand(packet, sizeof(packet), 0x1234, command), "unknown protocol version rejected");
    packet[2] = 1;
    packet[7] = 1;
    check(!decodeRadioCommand(packet, sizeof(packet), 0x1234, command), "reserved radio byte rejected");

    State reported;
    reported.alarm = true;
    reported.powerFailed = true;
    uint8_t out[fireproto::kMaxPacketSize]{};
    fireproto::ActuatorStatus status;
    const size_t size = encodeRadioStatus(out, 0x1234, 0xBEEF, reported);
    check(size == fireproto::kActuatorStatusSize &&
          fireproto::decodeActuatorStatus(out, size, status) && status.nodeId == 0x1234 &&
          status.seq == 0xBEEF &&
          status.flags == (fireproto::flag::kAlarm | fireproto::flag::kPowerFailed),
          "status packet round trip");
    check(!decodeRadioCommand(out, size, 0x1234, command), "status packet is not a command");
    check(fireproto::seqNewer(0x0001, 0xFFFF) && !fireproto::seqNewer(0xFFFF, 0x0001),
          "sequence rollover");
}

#ifdef ARDUINO
inline void runSelfTests() {
    unsigned passed = 0, failed = 0;
    checkLogic([&](bool ok, const char* name) {
        Serial.printf("%s %s\n", ok ? "PASS" : "FAIL", name);
        if (ok) ++passed; else ++failed;
    });
    Serial.printf("SELFTEST passed=%u failed=%u (outputs not initialized)\n", passed, failed);
}
#endif
}  // namespace actuator
