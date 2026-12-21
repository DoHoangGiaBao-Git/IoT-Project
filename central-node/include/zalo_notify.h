#pragma once

#include <Arduino.h>
#include <WiFiClientSecure.h>
#include <UniversalZaloBot.h>

namespace zalo {

struct Config {
    const char* botToken = nullptr;
    const char* chatId = nullptr;
};

struct AlarmMessage {
    uint16_t sensorNodeId = 0;
};

namespace detail {

struct State {
    Config config;
    WiFiClientSecure client;
    UniversalZaloBot* bot = nullptr;
    bool initialized = false;
    bool hasSent = false;
    uint32_t lastSendAttempt = 0;
    uint32_t sendIntervalMs = 5000;
    uint8_t consecutiveFailures = 0;
};

inline State& state() {
    static State value;
    return value;
}

inline void updateTask(void*) {
    State& s = state();
    s.bot->setDebug(true);
    s.bot->onText([](const Message& message) {
        Serial.printf("Zalo: Chat ID: %s\n", message.chatId.c_str());
    });

    while (s.initialized) {
        s.bot->handleUpdate();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    vTaskDelete(nullptr);
}

inline bool sendMessage(const String& text) {
    State& s = state();
    if (!s.initialized || !s.bot || !s.config.chatId ||
        strlen(s.config.chatId) == 0) {
        Serial.println("Zalo: Set the destination chat ID before sending");
        return false;
    }

    const uint32_t now = millis();
    if (s.hasSent && now - s.lastSendAttempt < s.sendIntervalMs)
        return false;
    s.lastSendAttempt = now;
    s.hasSent = true;

    const bool success = s.bot->sendMessage(s.config.chatId, text);
    if (success) {
        s.consecutiveFailures = 0;
        Serial.println("Zalo: Message sent successfully");
    } else {
        if (s.consecutiveFailures < UINT8_MAX)
            ++s.consecutiveFailures;
        Serial.printf("Zalo: Message failed (consecutive failures: %u)\n",
                      s.consecutiveFailures);
    }
    return success;
}

}  // namespace detail

inline bool begin(const Config& config) {
    detail::State& s = detail::state();
    s.config = config;
    s.initialized = false;

    if (!config.botToken || strlen(config.botToken) == 0) {
        Serial.println("Zalo: Not configured (missing bot token)");
        return false;
    }

    s.client.setInsecure();
    s.bot = new UniversalZaloBot(config.botToken, s.client, true);
    if (!s.bot) {
        Serial.println("Zalo: Failed to create bot client");
        return false;
    }
    s.bot->setLongPollTimeout(5);
    s.initialized = true;

    if (!config.chatId || strlen(config.chatId) == 0) {
        Serial.println("Zalo: Send the bot a message; chat ID will appear below");
        if (xTaskCreatePinnedToCore(detail::updateTask, "zalo_updates",
                                    12288, nullptr, 1, nullptr, 0) != pdPASS) {
            s.initialized = false;
            Serial.println("Zalo: Failed to start update listener");
            return false;
        }
    } else {
        Serial.println("Zalo: Bot notification initialized");
    }
    return true;
}

inline bool sendAlarm(const AlarmMessage& msg) {
    const String text = String("Fire detected by sensor node number #") +
                        String(msg.sensorNodeId) + "!";
    return detail::sendMessage(text);
}

inline bool sendText(const String& text) {
    return detail::sendMessage(text);
}

inline bool sendTest() {
    return sendText("Fire alarm bot initialized successfully!");
}

inline bool isReady() {
    const detail::State& s = detail::state();
    return s.initialized && s.bot && s.config.chatId &&
           strlen(s.config.chatId) > 0;
}

inline uint8_t getFailureCount() {
    return detail::state().consecutiveFailures;
}

inline void setSendInterval(uint32_t intervalMs) {
    detail::state().sendIntervalMs = intervalMs;
}

}  // namespace zalo
