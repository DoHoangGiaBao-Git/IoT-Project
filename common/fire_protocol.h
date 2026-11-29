#pragma once
// Giao thuc ESP-NOW dung chung cho sensor, actuator va central node.
// Khong phu thuoc Arduino/FreeRTOS: co the include o moi node va test tren may tinh.
// Moi goi duoc ma hoa tung byte (little-endian), KHONG gui thang struct C++.
//
// Header 6 byte chung:
//   [0] 'F'  [1] 'A'  [2] version = 1  [3] type  [4..5] nodeId (LE)
//   - Command: nodeId = actuator NHAN lenh.
//   - ActuatorStatus / SensorReport: nodeId = node GUI goi.
//
// Command        (Central -> Actuator, 8 byte):  [6] code 1..3  [7] reserved 0
// ActuatorStatus (Actuator -> Central, 10 byte): [6] flags [7] reserved 0 [8..9] seq
// SensorReport   (Sensor  -> Central, 14 byte):  [6] flags [7] reserved 0 [8..9] seq
//                                                [10..11] nhiet do x10 (int16) [12..13] MQ2 raw
#include <stddef.h>
#include <stdint.h>

namespace fireproto {
constexpr uint8_t kVersion = 1;
constexpr size_t kHeaderSize = 6;
constexpr size_t kCommandSize = 8;
constexpr size_t kActuatorStatusSize = 10;
constexpr size_t kSensorReportSize = 14;
constexpr size_t kMaxPacketSize = kSensorReportSize;

enum class PacketType : uint8_t { Command = 1, ActuatorStatus = 2, SensorReport = 3 };
enum class CommandCode : uint8_t { Alarm = 1, Reset = 2, Status = 3 };

// Bit trong byte flags. Bit khong dung phai bang 0.
namespace flag {
constexpr uint8_t kAlarm = 1u << 0;        // Actuator: dang bao chay. Sensor: phat hien nguy co.
constexpr uint8_t kPowerFailed = 1u << 1;  // Mat dien luoi, dang yeu cau dung pin.
constexpr uint8_t kHighTemp = 1u << 2;     // Sensor: nhiet do vuot nguong.
constexpr uint8_t kSmoke = 1u << 3;        // Sensor: khoi/gas vuot nguong.
constexpr uint8_t kTempValid = 1u << 4;    // Sensor: doc DHT thanh cong.
constexpr uint8_t kSmokeReady = 1u << 5;   // Sensor: MQ2 da lam nong xong.
constexpr uint8_t kActuatorMask = kAlarm | kPowerFailed;
constexpr uint8_t kSensorMask = kAlarm | kPowerFailed | kHighTemp | kSmoke | kTempValid | kSmokeReady;
}  // namespace flag

struct ActuatorStatus {
    uint16_t nodeId = 0;
    uint16_t seq = 0;
    uint8_t flags = 0;
};

struct SensorReport {
    uint16_t nodeId = 0;
    uint16_t seq = 0;
    uint8_t flags = 0;
    int16_t tempDeciC = 0;  // 25.3 C -> 253. Chi co nghia khi co kTempValid.
    uint16_t smokeRaw = 0;  // ADC raw 0..4095, khong phai ppm.
};

namespace detail {
inline void put16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline uint16_t get16(const uint8_t* p) { return uint16_t(p[0] | uint16_t(p[1]) << 8); }
inline void putHeader(uint8_t* p, PacketType type, uint16_t nodeId) {
    p[0] = 'F'; p[1] = 'A'; p[2] = kVersion; p[3] = uint8_t(type);
    put16(p + 4, nodeId);
}
inline bool checkHeader(const uint8_t* p, size_t size, size_t expected, PacketType type) {
    return p && size == expected && p[0] == 'F' && p[1] == 'A' &&
           p[2] == kVersion && p[3] == uint8_t(type);
}
}  // namespace detail

// Doc loai goi de central biet goi den tu sensor hay actuator. false = khong phai goi FA v1.
inline bool peekType(const uint8_t* data, size_t size, PacketType& type) {
    if (!data || size < kHeaderSize || data[0] != 'F' || data[1] != 'A' || data[2] != kVersion)
        return false;
    type = PacketType(data[3]);
    return true;
}

// ---- Command: Central -> Actuator ----
inline size_t encodeCommand(uint8_t* out, uint16_t targetNodeId, CommandCode code) {
    detail::putHeader(out, PacketType::Command, targetNodeId);
    out[6] = uint8_t(code);
    out[7] = 0;
    return kCommandSize;
}
inline bool decodeCommand(const uint8_t* data, size_t size, uint16_t& targetNodeId, CommandCode& code) {
    if (!detail::checkHeader(data, size, kCommandSize, PacketType::Command) || data[7] != 0)
        return false;
    if (data[6] < 1 || data[6] > 3) return false;
    targetNodeId = detail::get16(data + 4);
    code = CommandCode(data[6]);
    return true;
}

// ---- ActuatorStatus: Actuator -> Central ----
inline size_t encodeActuatorStatus(uint8_t* out, const ActuatorStatus& s) {
    detail::putHeader(out, PacketType::ActuatorStatus, s.nodeId);
    out[6] = s.flags & flag::kActuatorMask;
    out[7] = 0;
    detail::put16(out + 8, s.seq);
    return kActuatorStatusSize;
}
inline bool decodeActuatorStatus(const uint8_t* data, size_t size, ActuatorStatus& s) {
    if (!detail::checkHeader(data, size, kActuatorStatusSize, PacketType::ActuatorStatus) ||
        data[7] != 0 || (data[6] & ~flag::kActuatorMask) != 0) return false;
    s.nodeId = detail::get16(data + 4);
    s.flags = data[6];
    s.seq = detail::get16(data + 8);
    return true;
}

// ---- SensorReport: Sensor -> Central ----
inline size_t encodeSensorReport(uint8_t* out, const SensorReport& r) {
    detail::putHeader(out, PacketType::SensorReport, r.nodeId);
    out[6] = r.flags & flag::kSensorMask;
    out[7] = 0;
    detail::put16(out + 8, r.seq);
    detail::put16(out + 10, uint16_t(r.tempDeciC));
    detail::put16(out + 12, r.smokeRaw);
    return kSensorReportSize;
}
inline bool decodeSensorReport(const uint8_t* data, size_t size, SensorReport& r) {
    if (!detail::checkHeader(data, size, kSensorReportSize, PacketType::SensorReport) ||
        data[7] != 0 || (data[6] & ~flag::kSensorMask) != 0) return false;
    r.nodeId = detail::get16(data + 4);
    r.flags = data[6];
    r.seq = detail::get16(data + 8);
    r.tempDeciC = int16_t(detail::get16(data + 10));
    r.smokeRaw = detail::get16(data + 12);
    return true;
}

// Sequence 16 bit co quay vong: true neu a moi hon b (dung o central de bo goi cu/lap).
inline bool seqNewer(uint16_t a, uint16_t b) { return a != b && uint16_t(a - b) < 0x8000u; }
}  // namespace fireproto
