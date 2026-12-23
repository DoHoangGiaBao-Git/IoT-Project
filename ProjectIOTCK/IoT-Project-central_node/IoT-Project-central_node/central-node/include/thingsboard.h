#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <stdio.h>

#include "central_radio.h"

// Send all node telemetry through one ThingsBoard device: Central Gateway.
namespace thingsboard {
namespace detail {

constexpr uint8_t kQueueSize = 16;
constexpr size_t kPayloadSize = 256;

struct State {
    WiFiClient network;
    PubSubClient mqtt;
    const char* host = nullptr;
    const char* token = nullptr;
    uint32_t lastAttempt = 0;
    uint32_t lastPublishAttempt = 0;
    char pending[kQueueSize][kPayloadSize]{};
    uint8_t head = 0;
    uint8_t count = 0;
    uint32_t dropped = 0;

    State() : mqtt(network) {}
};

inline State& state() {
    static State value;
    return value;
}

inline bool connectMqtt() {
    State& s = state();
    if (WiFi.status() != WL_CONNECTED || !s.host || !s.token) return false;
    return s.mqtt.connected() || s.mqtt.connect("central-gateway", s.token, nullptr);
}

inline bool enqueue(const char* payload) {
    State& s = state();
    if (s.count == kQueueSize) {
        s.head = uint8_t((s.head + 1) % kQueueSize);  // keep the most recent readings
        --s.count;
        ++s.dropped;
    }
    const uint8_t slot = uint8_t((s.head + s.count) % kQueueSize);
    snprintf(s.pending[slot], kPayloadSize, "%s", payload);
    ++s.count;
    return true;
}

}  // namespace detail

// Connect central to the Wi-Fi router. ESP-NOW must use the router's channel.
inline bool begin(const char* ssid, const char* password,
                  const char* host, const char* deviceToken) {
    detail::State& s = detail::state();
    s.host = host;
    s.token = deviceToken;
    s.mqtt.setServer(host, 1883);
    s.mqtt.setBufferSize(512);
    s.lastAttempt = millis() - 5000;

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(ssid, password);
    const uint32_t started = millis();
    while (WiFi.status() != WL_CONNECTED && uint32_t(millis() - started) < 20000)
        delay(250);
    if (WiFi.status() != WL_CONNECTED) {
        Serial.printf("Wi-Fi connection timed out; status=%d\n", int(WiFi.status()));
        return false;
    }
    return WiFi.status() == WL_CONNECTED;
}

// Keep MQTT alive and retry its connection every five seconds.
inline void loop() {
    detail::State& s = detail::state();
    const uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED) {
        if (uint32_t(now - s.lastAttempt) >= 5000) {
            s.lastAttempt = now;
            WiFi.reconnect();
        }
        return;
    }

    s.mqtt.loop();
    if (!s.mqtt.connected() && uint32_t(now - s.lastAttempt) >= 5000) {
        s.lastAttempt = now;
        if (!detail::connectMqtt()) return;
    }

    if (s.mqtt.connected() && s.count &&
        uint32_t(now - s.lastPublishAttempt) >= 50) {
        s.lastPublishAttempt = now;
        if (s.mqtt.publish("v1/devices/me/telemetry", s.pending[s.head])) {
            s.head = uint8_t((s.head + 1) % detail::kQueueSize);
            --s.count;
        } else {
            s.mqtt.disconnect();  // retry after reconnect
        }
    }

    if (s.dropped) {
        Serial.printf("ThingsBoard queue full; dropped %lu old readings\n",
                      static_cast<unsigned long>(s.dropped));
        s.dropped = 0;
    }
}

// Publish one decoded ESP-NOW message to v1/devices/me/telemetry.
inline bool publish(const central_radio::Message& message) {
    char json[detail::kPayloadSize];
    int length = -1;
    if (message.type == fireproto::PacketType::SensorReport) {
        const fireproto::SensorReport& r = message.sensor;
        const uint8_t f = r.flags;
        length = snprintf(json, sizeof(json),
            "{\"sensor_%u_temperatureC\":%.1f,\"sensor_%u_smokeRaw\":%u,"
            "\"sensor_%u_alarm\":%s,\"sensor_%u_highTemp\":%s,"
            "\"sensor_%u_smoke\":%s,\"sensor_%u_powerFailed\":%s,"
            "\"sensor_%u_temperatureValid\":%s,\"sensor_%u_smokeReady\":%s}",
            unsigned(r.nodeId), r.tempDeciC / 10.0f, unsigned(r.nodeId), unsigned(r.smokeRaw),
            unsigned(r.nodeId), (f & fireproto::flag::kAlarm) ? "true" : "false",
            unsigned(r.nodeId), (f & fireproto::flag::kHighTemp) ? "true" : "false",
            unsigned(r.nodeId), (f & fireproto::flag::kSmoke) ? "true" : "false",
            unsigned(r.nodeId), (f & fireproto::flag::kPowerFailed) ? "true" : "false",
            unsigned(r.nodeId), (f & fireproto::flag::kTempValid) ? "true" : "false",
            unsigned(r.nodeId), (f & fireproto::flag::kSmokeReady) ? "true" : "false");
    } else if (message.type == fireproto::PacketType::ActuatorStatus) {
        const fireproto::ActuatorStatus& a = message.actuator;
        length = snprintf(json, sizeof(json),
            "{\"actuator_%u_alarm\":%s,\"actuator_%u_powerFailed\":%s}",
            unsigned(a.nodeId), (a.flags & fireproto::flag::kAlarm) ? "true" : "false",
            unsigned(a.nodeId), (a.flags & fireproto::flag::kPowerFailed) ? "true" : "false");
    }

    if (length <= 0 || size_t(length) >= sizeof(json)) return false;
    return detail::enqueue(json);
}

}  // namespace thingsboard
