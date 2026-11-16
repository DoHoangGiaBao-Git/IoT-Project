#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <string.h>
#include "config.h"
#include "radio.h"
#include "radio_protocol.h"

namespace actuator {
namespace {
struct Packet { uint8_t bytes[kRadioPacketSize]; };
QueueHandle_t rxQueue = nullptr;

// Arduino-ESP32 2.0.17 callback signature. Wi-Fi task context, not an ISR.
void onReceive(const uint8_t* mac, const uint8_t* data, int length) {
    if (!mac || !data || length != int(kRadioPacketSize) ||
        memcmp(mac, config::kCentralMac, 6) != 0) return;
    Packet packet{};
    memcpy(packet.bytes, data, sizeof(packet.bytes));
    // Bounded callback; no waiting. There is no application ACK in protocol v1.
    xQueueSend(rxQueue, &packet, 0);
}
}  // namespace

bool beginRadio() {
    bool configured = false;
    for (uint8_t octet : config::kCentralMac) configured |= octet != 0;
    if (!config::kEnableEspNow || !configured) {
        Serial.println("RADIO DISABLED: configure kCentralMac / kWifiChannel / kNodeId");
        return false;
    }
    if ((config::kCentralMac[0] & 1) != 0) {
        Serial.println("RADIO ERROR: Central must have a unicast station MAC");
        return false;
    }
    rxQueue = xQueueCreate(8, sizeof(Packet));
    if (!rxQueue) return false;
    if (!WiFi.mode(WIFI_STA) || !WiFi.setSleep(false) ||
        esp_wifi_set_channel(config::kWifiChannel, WIFI_SECOND_CHAN_NONE) != ESP_OK ||
        esp_now_init() != ESP_OK) {
        vQueueDelete(rxQueue);
        rxQueue = nullptr;
        Serial.println("RADIO ERROR: initialization failed; local controls remain available");
        return false;
    }
    if (esp_now_register_recv_cb(onReceive) != ESP_OK) {
        esp_now_deinit();
        vQueueDelete(rxQueue);
        rxQueue = nullptr;
        Serial.println("RADIO ERROR: callback registration failed");
        return false;
    }
    Serial.printf("RADIO READY mac=%s node=%u channel=%u\n",
                  WiFi.macAddress().c_str(), config::kNodeId, config::kWifiChannel);
    return true;
}

bool receiveRadioCommand(Command& command) {
    if (!rxQueue) return false;
    Packet packet{};
    // Drain a bounded batch, including malformed packets before a valid one.
    for (unsigned i = 0; i < 8; ++i) {
        if (xQueueReceive(rxQueue, &packet, 0) != pdTRUE) return false;
        if (decodeRadioCommand(packet.bytes, sizeof(packet.bytes), config::kNodeId, command))
            return true;
    }
    return false;
}
}  // namespace actuator
