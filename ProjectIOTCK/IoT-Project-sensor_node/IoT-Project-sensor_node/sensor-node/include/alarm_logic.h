#pragma once

#include <math.h>

#include "config.h"
#include "fire_protocol.h"
#include "sensor_data.h"

struct AlarmState {
    bool highTemperature = false;
    bool smokeDetected = false;

    bool active() const { return highTemperature || smokeDetected; }
};

// Khong phu thuoc GPIO/RTOS, co the tai su dung cho cac buoc sau.
inline AlarmState evaluateAlarm(const SensorReading& reading, AlarmState previous) {
    // DHT loi: giu canh bao nhiet do cu den khi co mau hop le.
    if (reading.temperatureValid) {
        if (reading.temperatureC >= Config::TEMP_ON_C) previous.highTemperature = true;
        else if (reading.temperatureC <= Config::TEMP_OFF_C) previous.highTemperature = false;
    }
    if (reading.smokeReady && Config::MQ2_DIGITAL) {
        // Che do digital: smokeRaw = 1 khi DO keo LOW (module da so sanh voi nguong bien tro).
        previous.smokeDetected = reading.smokeRaw != 0;
    } else if (reading.smokeReady) {
        if (reading.smokeRaw >= Config::SMOKE_ON) previous.smokeDetected = true;
        else if (reading.smokeRaw <= Config::SMOKE_OFF) previous.smokeDetected = false;
    }
    return previous;
}

// Loc doi trang thai: chi nhan khi gia tri giu nguyen du debounceMs. Chiu duoc tran millis().
class DebouncedInput {
public:
    bool update(bool active, uint32_t now, uint32_t debounceMs) {
        if (active != candidate_) {
            candidate_ = active;
            changedAt_ = now;
        }
        if (candidate_ != stable_ && uint32_t(now - changedAt_) >= debounceMs) stable_ = candidate_;
        return stable_;
    }
private:
    bool candidate_ = false;
    bool stable_ = false;
    uint32_t changedAt_ = 0;
};

// Goi tin gui central. nodeId/seq do radio dien.
inline fireproto::SensorReport makeReport(const SensorReading& reading, const AlarmState& state,
                                          bool powerFailed) {
    namespace f = fireproto::flag;
    fireproto::SensorReport report;
    report.flags = (state.active() ? f::kAlarm : 0) | (powerFailed ? f::kPowerFailed : 0) |
                   (state.highTemperature ? f::kHighTemp : 0) |
                   (state.smokeDetected ? f::kSmoke : 0) |
                   (reading.temperatureValid ? f::kTempValid : 0) |
                   (reading.smokeReady ? f::kSmokeReady : 0);
    if (reading.temperatureValid) {
        float deci = roundf(reading.temperatureC * 10.0f);
        if (deci > 32767.0f) deci = 32767.0f;
        if (deci < -32768.0f) deci = -32768.0f;
        report.tempDeciC = int16_t(deci);
    }
    report.smokeRaw = reading.smokeRaw;
    return report;
}
