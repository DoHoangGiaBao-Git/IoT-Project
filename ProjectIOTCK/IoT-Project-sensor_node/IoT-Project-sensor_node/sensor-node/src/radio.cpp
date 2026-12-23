#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <string.h>

#include "config.h"
#include "radio.h"

namespace {
bool radioReady = false;
uint16_t txSeq = 0;
// Ghi trong callback Wi-Fi, doc trong radio task. 32 bit doc/ghi nguyen tu tren C3.
volatile uint32_t txFailures = 0;
uint32_t reportedFailures = 0;

// Arduino-ESP32 2.0.17: chay trong task Wi-Fi, khong phai ISR. Chi dem, khong Serial.
void onSent(const uint8_t*, esp_now_send_status_t status) {
    if (status != ESP_NOW_SEND_SUCCESS) txFailures = txFailures + 1;
}
}  // namespace

bool beginRadio() {
    bool configured = false;
    for (uint8_t octet : Config::CENTRAL_MAC) configured |= octet != 0;
    if (!Config::ENABLE_ESPNOW || !configured) {
        Serial.println("RADIO DISABLED: cau hinh CENTRAL_MAC / WIFI_CHANNEL / NODE_ID trong config.h");
        return false;
    }
    if ((Config::CENTRAL_MAC[0] & 1) != 0) {
        Serial.println("RADIO ERROR: CENTRAL_MAC phai la unicast station MAC");
        return false;
    }
    if (!WiFi.mode(WIFI_STA) || !WiFi.setSleep(false) ||
        esp_wifi_set_channel(Config::WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE) != ESP_OK ||
        esp_now_init() != ESP_OK) {
        Serial.println("RADIO ERROR: khoi tao that bai; canh bao tai cho van hoat dong");
        return false;
    }
    esp_now_peer_info_t peer{};
    memcpy(peer.peer_addr, Config::CENTRAL_MAC, sizeof(peer.peer_addr));
    peer.channel = Config::WIFI_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    if (esp_now_register_send_cb(onSent) != ESP_OK || esp_now_add_peer(&peer) != ESP_OK) {
        esp_now_deinit();
        Serial.println("RADIO ERROR: khong them duoc central peer");
        return false;
    }
    radioReady = true;
    Serial.printf("RADIO READY mac=%s node=%u channel=%u\n",
                  WiFi.macAddress().c_str(), Config::NODE_ID, Config::WIFI_CHANNEL);
    return true;
}

bool sendSensorReport(fireproto::SensorReport report) {
    if (!radioReady) return false;
    const uint32_t failures = txFailures;
    if (failures != reportedFailures) {
        Serial.printf("RADIO WARN: %lu goi khong duoc central xac nhan\n",
                      static_cast<unsigned long>(failures - reportedFailures));
        reportedFailures = failures;
    }
    report.nodeId = Config::NODE_ID;
    report.seq = ++txSeq;
    uint8_t packet[fireproto::kSensorReportSize];
    const size_t size = fireproto::encodeSensorReport(packet, report);
    return esp_now_send(Config::CENTRAL_MAC, packet, size) == ESP_OK;
}
