#pragma once
#include <stddef.h>
#include <stdint.h>
#include "fire_protocol.h"  // common/: dinh dang goi dung chung voi central va sensor.
#include "logic.h"

namespace actuator {
constexpr size_t kRadioPacketSize = fireproto::kCommandSize;

// Chi nhan lenh gui dung nodeId cua actuator nay.
inline bool decodeRadioCommand(const uint8_t* data, size_t size,
                               uint16_t nodeId, Command& command) {
    uint16_t target = 0;
    fireproto::CommandCode code{};
    if (!fireproto::decodeCommand(data, size, target, code) || target != nodeId) return false;
    switch (code) {
        case fireproto::CommandCode::Alarm: command = Command::Alarm; return true;
        case fireproto::CommandCode::Reset: command = Command::Reset; return true;
        case fireproto::CommandCode::Status: command = Command::Status; return true;
    }
    return false;
}

// Trang thai gui ve central sau moi thay doi, moi lenh va moi heartbeat.
inline size_t encodeRadioStatus(uint8_t* out, uint16_t nodeId, uint16_t seq, const State& state) {
    fireproto::ActuatorStatus status;
    status.nodeId = nodeId;
    status.seq = seq;
    status.flags = (state.alarm ? fireproto::flag::kAlarm : 0) |
                   (state.powerFailed ? fireproto::flag::kPowerFailed : 0);
    return fireproto::encodeActuatorStatus(out, status);
}
}  // namespace actuator
