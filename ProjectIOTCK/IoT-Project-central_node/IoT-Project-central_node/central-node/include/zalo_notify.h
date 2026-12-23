#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalZaloBot.h>
#include <stdio.h>

// Lightweight Zalo Bot notification wrapper for ESP32 / ESP32-C3.
namespace zalo {

struct Config {
    const char* botToken = nullptr;
    const char* chatId = nullptr;
    uint32_t alarmCooldownMs = 30000;
};

struct AlarmMessage {
    uint16_t sensorNodeId = 0;
    float tempC = 0.0f;
    uint16_t smokeRaw = 0;
    bool tempValid = false;
    bool highTemp = false;
    bool smoke = false;
};

namespace detail {

struct State {
    WiFiClientSecure client;
    UniversalZaloBot* bot = nullptr;
    String chatId;
    uint32_t alarmCooldownMs = 30000;
    uint32_t lastAlarmSentAt = 0;
    uint32_t lastPollAt = 0;
    bool hasSentAlarm = false;
    bool initialized = false;
};

inline State& state() {
    static State value;
    return value;
}

}  // namespace detail

inline bool begin(const Config& config) {
    detail::State& s = detail::state();
    if (!config.botToken || config.botToken[0] == '\0') {
        Serial.println("Zalo: Missing bot token");
        return false;
    }

    s.client.setInsecure();
    if (s.bot != nullptr) {
        delete s.bot;
        s.bot = nullptr;
    }

    s.bot = new UniversalZaloBot(String(config.botToken), s.client, false);
    if (!s.bot) {
        Serial.println("Zalo: Allocation failed");
        return false;
    }

    // 5s HTTP timeout for TLS handshake stability on ESP32-C3 / mobile hotspot.
    s.bot->setHttpTimeout(5000);
    s.bot->setLongPollTimeout(1);
    s.alarmCooldownMs = config.alarmCooldownMs;
    s.hasSentAlarm = false;
    s.chatId = (config.chatId && config.chatId[0] != '\0') ? String(config.chatId) : String();

    if (WiFi.status() == WL_CONNECTED) {
        const String botName = s.bot->getBotName();
        Serial.printf("Zalo: Bot initialized (%s)\n", botName.c_str());
    }

    s.initialized = true;
    return true;
}

inline bool isReady() {
    detail::State& s = detail::state();
    return s.initialized && s.bot != nullptr && s.chatId.length() > 0;
}

// Optional helper when chatId is left empty: polls once every 5s to discover chatId.
inline void loop() {
    detail::State& s = detail::state();
    if (!s.initialized || !s.bot || s.chatId.length() > 0 || WiFi.status() != WL_CONNECTED) {
        return;
    }

    const uint32_t now = millis();
    if (uint32_t(now - s.lastPollAt) < 5000) return;
    s.lastPollAt = now;

    const Message incoming = s.bot->getUpdates();
    if (incoming.type != MESSAGE_UNKNOWN && incoming.chatId.length() > 0) {
        s.chatId = incoming.chatId;
        Serial.printf("Zalo: Discovered chat ID: %s (from %s)\n",
                      s.chatId.c_str(), incoming.userName.c_str());
    }
}

inline bool sendTest() {
    detail::State& s = detail::state();
    if (!isReady() || WiFi.status() != WL_CONNECTED) return false;

    const bool ok = s.bot->sendMessage(
        s.chatId,
        "He thong bao chay Central Node (ESP32-C3) da san sang hoat dong.");
    Serial.println(ok ? "Zalo: Test message sent" : "Zalo: Test message failed");
    return ok;
}

inline bool sendAlarm(const AlarmMessage& msg) {
    detail::State& s = detail::state();
    if (!isReady() || WiFi.status() != WL_CONNECTED) return false;

    const uint32_t now = millis();
    if (s.hasSentAlarm && uint32_t(now - s.lastAlarmSentAt) < s.alarmCooldownMs) {
        return true;  // Cooldown active; avoid flooding Zalo every 2s.
    }

    char text[256];
    if (msg.tempValid) {
        snprintf(text, sizeof(text),
                 "CANH BAO CHAY! Sensor %u phat hien nguy co (%s%s%s) | Nhiet do: %.1f C | MQ2: %u.",
                 unsigned(msg.sensorNodeId),
                 msg.highTemp ? "NHIET CAO" : "",
                 (msg.highTemp && msg.smoke) ? " + " : "",
                 msg.smoke ? "KHOI/GAS" : (!msg.highTemp ? "BAO DONG" : ""),
                 msg.tempC,
                 unsigned(msg.smokeRaw));
    } else {
        snprintf(text, sizeof(text),
                 "CANH BAO CHAY! Sensor %u phat hien nguy co | MQ2: %u.",
                 unsigned(msg.sensorNodeId),
                 unsigned(msg.smokeRaw));
    }

    const bool ok = s.bot->sendMessage(s.chatId, String(text));
    if (ok) {
        s.hasSentAlarm = true;
        s.lastAlarmSentAt = now;
        Serial.printf("Zalo: Alarm notification sent for Sensor %u\n", unsigned(msg.sensorNodeId));
    } else {
        Serial.println("Zalo: Alarm notification failed");
    }
    return ok;
}

}  // namespace zalo
