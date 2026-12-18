#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_err.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <string.h>

#include "fire_protocol.h"

// Small ESP-NOW adapter for the central node.
// All nodes must use the same Wi-Fi channel. Actuator IDs must be unique.
namespace central_radio {

constexpr uint8_t kMaxActuators = 20;

struct Message {
    fireproto::PacketType type{};
    fireproto::SensorReport sensor{};
    fireproto::ActuatorStatus actuator{};
};

namespace detail {

struct Packet {
    uint8_t mac[6];
    uint8_t bytes[fireproto::kMaxPacketSize];
    uint8_t size;
};

struct ActuatorPeer {
    uint16_t nodeId = 0;
    uint8_t mac[6]{};
    bool used = false;
};

struct State {
    QueueHandle_t rxQueue = nullptr;
    ActuatorPeer actuators[kMaxActuators]{};
    uint8_t channel = 1;
    bool ready = false;
};

inline State& state() {
    static State value;
    return value;
}

inline void onReceive(const uint8_t* mac, const uint8_t* data, int length) {
    State& s = state();
    if (!s.rxQueue || !mac || !data || length <= 0 ||
        length > int(fireproto::kMaxPacketSize)) return;

    Packet packet{};
    memcpy(packet.mac, mac, sizeof(packet.mac));
    memcpy(packet.bytes, data, size_t(length));
    packet.size = uint8_t(length);
    xQueueSend(s.rxQueue, &packet, 0);
}

inline bool addActuatorPeer(uint16_t nodeId, const uint8_t* mac) {
    State& s = state();
    ActuatorPeer* freeSlot = nullptr;
    for (ActuatorPeer& peer : s.actuators) {
        if (peer.used && peer.nodeId == nodeId) {
            return memcmp(peer.mac, mac, 6) == 0;
        }
        if (!peer.used && !freeSlot) freeSlot = &peer;
    }
    if (!freeSlot) return false;

    if (!esp_now_is_peer_exist(mac)) {
        esp_now_peer_info_t peer{};
        memcpy(peer.peer_addr, mac, 6);
        peer.channel = s.channel;
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = false;
        if (esp_now_add_peer(&peer) != ESP_OK) return false;
    }

    freeSlot->nodeId = nodeId;
    memcpy(freeSlot->mac, mac, 6);
    freeSlot->used = true;
    return true;
}

}  // namespace detail

// Start ESP-NOW in station mode. Configure sensor/actuator CENTRAL_MAC values
// with this ESP32's station MAC, and use the same channel on every node.
inline bool begin(uint8_t channel = 1) {
    detail::State& s = detail::state();
    if (s.ready) return true;
    if (channel < 1 || channel > 13) return false;

    s.rxQueue = xQueueCreate(8, sizeof(detail::Packet));
    if (!s.rxQueue) {
        Serial.println("ESP-NOW: RX queue allocation failed");
        return false;
    }

    if (WiFi.getMode() != WIFI_STA && !WiFi.mode(WIFI_STA)) {
        Serial.println("ESP-NOW: could not configure Wi-Fi station mode");
        vQueueDelete(s.rxQueue);
        s.rxQueue = nullptr;
        return false;
    }
    WiFi.setSleep(false);

    if (WiFi.status() == WL_CONNECTED && WiFi.channel() != channel) {
        Serial.printf("ESP-NOW: requested channel %u, connected Wi-Fi is on channel %u\n",
                      channel, WiFi.channel());
        vQueueDelete(s.rxQueue);
        s.rxQueue = nullptr;
        return false;
    }
    if (WiFi.status() != WL_CONNECTED &&
        esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) {
        Serial.println("ESP-NOW: could not set Wi-Fi channel");
        vQueueDelete(s.rxQueue);
        s.rxQueue = nullptr;
        return false;
    }

    const esp_err_t initResult = esp_now_init();
    if (initResult != ESP_OK) {
        Serial.printf("ESP-NOW: esp_now_init failed: %s (0x%X)\n",
                      esp_err_to_name(initResult), unsigned(initResult));
        vQueueDelete(s.rxQueue);
        s.rxQueue = nullptr;
        return false;
    }

    const esp_err_t callbackResult = esp_now_register_recv_cb(detail::onReceive);
    if (callbackResult != ESP_OK) {
        Serial.printf("ESP-NOW: receive callback registration failed: %s (0x%X)\n",
                      esp_err_to_name(callbackResult), unsigned(callbackResult));
        esp_now_deinit();
        vQueueDelete(s.rxQueue);
        s.rxQueue = nullptr;
        return false;
    }

    s.channel = channel;
    s.ready = true;
    return true;
}

// Read the next valid sensor report or actuator status without blocking.
inline bool receive(Message& message) {
    detail::State& s = detail::state();
    if (!s.ready) return false;

    detail::Packet packet{};
    for (unsigned i = 0; i < 8; ++i) {
        if (xQueueReceive(s.rxQueue, &packet, 0) != pdTRUE) return false;

        fireproto::PacketType type{};
        if (!fireproto::peekType(packet.bytes, packet.size, type)) continue;

        if (type == fireproto::PacketType::SensorReport) {
            if (fireproto::decodeSensorReport(packet.bytes, packet.size, message.sensor)) {
                message.type = type;
                return true;
            }
        } else if (type == fireproto::PacketType::ActuatorStatus) {
            if (fireproto::decodeActuatorStatus(packet.bytes, packet.size, message.actuator)) {
                message.type = type;
                // The actuator's first status packet teaches central its MAC.
                detail::addActuatorPeer(message.actuator.nodeId, packet.mac);
                return true;
            }
        }
    }
    return false;
}

// Send one addressed control command to an actuator that has reported status.
inline bool sendCommand(uint16_t actuatorId, fireproto::CommandCode command) {
    detail::State& s = detail::state();
    if (!s.ready || command < fireproto::CommandCode::Alarm ||
        command > fireproto::CommandCode::Status) return false;

    for (const detail::ActuatorPeer& peer : s.actuators) {
        if (!peer.used || peer.nodeId != actuatorId) continue;
        uint8_t packet[fireproto::kCommandSize];
        const size_t size = fireproto::encodeCommand(packet, actuatorId, command);
        return esp_now_send(peer.mac, packet, size) == ESP_OK;
    }
    return false;
}

// Send the same command to every actuator that has reported status.
inline uint8_t sendCommandToAll(fireproto::CommandCode command) {
    detail::State& s = detail::state();
    if (!s.ready || command < fireproto::CommandCode::Alarm ||
        command > fireproto::CommandCode::Status) return 0;

    uint8_t sent = 0;
    for (const detail::ActuatorPeer& peer : s.actuators) {
        if (peer.used && sendCommand(peer.nodeId, command)) ++sent;
    }
    return sent;
}

}  // namespace central_radio
