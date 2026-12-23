#pragma once

#include <stdint.h>

namespace Config {
// ESP32-C3-DevKitM-1. Tranh GPIO2/8/9 (strapping), 12-17 (flash), 18/19 (USB), 20/21 (UART0).
// true: doc chan DO cua module MQ2 (LOW = co gas, nguong chinh bang bien tro tren module).
// false: doc chan AO qua ADC, nguong SMOKE_ON/SMOKE_OFF ben duoi (cam thang AO vao GPIO0).
constexpr bool MQ2_DIGITAL = false;
// Cam thang AO cua MQ2 vao GPIO0 (ADC1_CH0). Luu y: cap 5V thi khi gas rat dac AO co the vuot 3.3V.
constexpr int MQ2_PIN = 0;
constexpr int POWER_FAIL_PIN = 3;  // LOW = mat dien luoi; INPUT_PULLUP.
constexpr int DHT_PIN = 4;
constexpr int BUZZER_PIN = 7;      // Coi thu dong KY-006 (chan S). Phat xung PWM qua LEDC.
constexpr int LED_PIN = 10;        // Qua dien tro 220-330 ohm xuong GND.
// -1 = chua lap. Mach chuyen nguon (UPS/power mux) phai tu chuyen sang pin.
constexpr int BATTERY_SELECT_PIN = -1;

constexpr uint32_t SAMPLE_MS = 2000;  // DHT11: khong doc qua nhanh.
constexpr uint32_t STALE_MS = 6000;
constexpr uint32_t MQ2_WARMUP_MS = 60000;  // Cho on dinh sau khi bat nguon.
constexpr uint32_t FAULT_BLINK_MS = 500;
constexpr uint32_t ALARM_PERIOD_MS = 50;   // Chu ky task alarm khi khong co mau moi.
constexpr uint32_t DEBOUNCE_MS = 200;      // Loc nhieu chan mat dien.
// KY-006 kieu to nhat quanh 2-2.5 kHz. LEDC kenh 0 (sensor khong dung servo).
constexpr uint32_t BUZZER_HZ = 2000;
constexpr uint8_t BUZZER_CHANNEL = 0;
constexpr uint8_t BUZZER_RESOLUTION = 10;  // Duty 512/1024 = 50%.

// Nguong demo, can hieu chinh tren phan cung thuc te.
// DHT11 chi do toi 50 C nen nguong phai thap hon 50.
constexpr float TEMP_ON_C = 40.0f;
constexpr float TEMP_OFF_C = 39.0f;
// Chi dung khi MQ2_DIGITAL = false. ADC raw 0..4095, KHONG phai ppm.
constexpr uint16_t SMOKE_ON = 2000;
constexpr uint16_t SMOKE_OFF = 1700;

// ESP-NOW toi central node.
constexpr bool ENABLE_ESPNOW = true;
constexpr uint8_t WIFI_CHANNEL = 6;   // Phai trung kenh Wi-Fi cua central.
constexpr uint16_t NODE_ID = 1;       // Rieng cho tung sensor node.
// Thay bang station MAC cua central. Toan 0 = radio tat, canh bao tai cho van chay.
constexpr uint8_t CENTRAL_MAC[6] = {0xD8, 0x3B, 0xDA, 0x26, 0x3C, 0x70};

constexpr int PINS[] = {MQ2_PIN, POWER_FAIL_PIN, DHT_PIN, BUZZER_PIN, LED_PIN, BATTERY_SELECT_PIN};
constexpr bool validPins(unsigned i = 0, unsigned j = 0) {
    return i == sizeof(PINS) / sizeof(PINS[0]) ? true
        : j == i ? ((PINS[i] == -1 || (PINS[i] >= 0 && PINS[i] <= 10 &&
                      PINS[i] != 2 && PINS[i] != 8 && PINS[i] != 9)) && validPins(i + 1, 0))
        : ((PINS[i] < 0 || PINS[i] != PINS[j]) && validPins(i, j + 1));
}
static_assert(validPins(), "GPIO khong hop le tren ESP32-C3, bi dat trung, hoac la chan strapping");
static_assert(MQ2_DIGITAL || (MQ2_PIN >= 0 && MQ2_PIN <= 4),
              "MQ2 analog phai dung ADC1 (GPIO0-4); ADC2 khong dung duoc khi bat Wi-Fi");
static_assert(TEMP_OFF_C < TEMP_ON_C && TEMP_ON_C < 50.0f, "Nguong nhiet sai hoac vuot tam do DHT11");
static_assert(SMOKE_OFF < SMOKE_ON, "Smoke hysteresis invalid");
static_assert(SAMPLE_MS >= 2000 && STALE_MS > SAMPLE_MS, "Timing invalid");
static_assert(WIFI_CHANNEL >= 1 && WIFI_CHANNEL <= 13, "Kenh Wi-Fi khong hop le");
static_assert(NODE_ID > 0, "Node ID 0 duoc danh rieng");
}  // namespace Config
