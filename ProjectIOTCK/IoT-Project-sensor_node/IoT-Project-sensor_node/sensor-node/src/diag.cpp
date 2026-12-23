// Firmware chan doan day noi DHT11 + MQ2. Chi build trong env sensor_c3_diag
// (main.cpp bi loai ra), khong dung FreeRTOS task / ESP-NOW.
//   pio run -e sensor_c3_diag --target upload
//   pio device monitor -e sensor_c3_diag
#include <Arduino.h>
#include <DHT.h>
#include <math.h>

#include "config.h"

static DHT dht(Config::DHT_PIN, DHT11);

void setup() {
    Serial.begin(115200);
    delay(1500);
    pinMode(Config::MQ2_PIN, INPUT);
    if (!Config::MQ2_DIGITAL) {
        analogReadResolution(12);
        analogSetPinAttenuation(Config::MQ2_PIN, ADC_11db);
    }
    pinMode(Config::LED_PIN, OUTPUT);
    ledcSetup(Config::BUZZER_CHANNEL, Config::BUZZER_HZ, Config::BUZZER_RESOLUTION);
    ledcAttachPin(Config::BUZZER_PIN, Config::BUZZER_CHANNEL);
    dht.begin();
    Serial.println();
    Serial.printf("=== DIAG sensor node: DHT11 + MQ2 %s ===\n",
                  Config::MQ2_DIGITAL ? "DO" : "AO (ADC)");
    Serial.printf("DHT DATA = GPIO%d, MQ2 %s = GPIO%d. In moi 2 giay.\n",
                  Config::DHT_PIN, Config::MQ2_DIGITAL ? "DO" : "AO", Config::MQ2_PIN);
}

void loop() {
    // 0) Thu LED va coi thu dong: luan phien bat / tat moi vong (2 giay).
    static bool outputsHigh = false;
    outputsHigh = !outputsHigh;
    digitalWrite(Config::LED_PIN, outputsHigh ? HIGH : LOW);
    ledcWrite(Config::BUZZER_CHANNEL, outputsHigh ? (1u << (Config::BUZZER_RESOLUTION - 1)) : 0);

    // 1) Muc nghi cua chan DATA: module DHT11 3 chan co dien tro keo len,
    //    nen khi da cap nguon va noi dung, chan nay phai la HIGH.
    pinMode(Config::DHT_PIN, INPUT);
    delay(5);
    const bool dataIdleHigh = digitalRead(Config::DHT_PIN) == HIGH;

    // 2) Doc DHT11 that.
    const float t = dht.readTemperature();
    const float h = dht.readHumidity();  // Dung lai ket qua lan doc vua roi.
    const bool dhtOk = isfinite(t) && isfinite(h);

    // 3) Doc MQ2: che do DO (digital) hoac AO (analog ADC 12-bit).
    const bool doHigh = Config::MQ2_DIGITAL ? (digitalRead(Config::MQ2_PIN) == HIGH) : false;
    const uint16_t aoRaw = Config::MQ2_DIGITAL ? 0 : uint16_t(analogRead(Config::MQ2_PIN));

    Serial.println("------------------------------------------------");
    Serial.printf("OUT  GPIO%d (LED) va GPIO%d (coi) = %s\n", Config::LED_PIN, Config::BUZZER_PIN,
                  outputsHigh ? "HIGH -> LED phai SANG, coi chu dong muc cao phai KEU"
                              : "LOW  -> LED phai TAT; coi KEU o luc nay = module kich muc THAP");
    Serial.printf("DHT  DATA luc nghi: %s\n", dataIdleHigh ? "HIGH (tot)" : "LOW (SAI)");
    if (dhtOk) {
        Serial.printf("DHT  doc duoc: T=%.1f C, H=%.0f %%  -> DHT OK\n", t, h);
    } else if (!dataIdleHigh) {
        Serial.println("DHT  doc LOI. DATA bi LOW: module chua co nguon hoac day DATA khong toi GPIO.");
        Serial.println("     -> Kiem tra thu tu chan in tren module (S/DATA, +/VCC, -/GND),");
        Serial.println("        VCC vao 3V3, GND vao GND, DATA vao dung chan so 4 tren board.");
    } else {
        Serial.println("DHT  doc LOI du DATA = HIGH: co the nham chan DATA voi VCC,");
        Serial.println("     DATA cam vao chan khac (khong phai GPIO4), hoac cam bien hong.");
        Serial.println("     -> Thu dao day DATA va VCC theo dung chu in tren module.");
    }

    if (Config::MQ2_DIGITAL) {
        Serial.printf("MQ2  DO = %s\n", doHigh ? "HIGH -> khong co gas (tot)" : "LOW -> code hieu la CO GAS");
        if (!doHigh) {
            Serial.println("     -> Den DO-LED tren MQ2 dang SANG? Van bien tro xanh toi khi den tat.");
            Serial.println("     -> Den DO-LED TAT? Day DO chua toi GPIO0 (hoac cam nham AO).");
        }
    } else {
        Serial.printf("MQ2  AO = %u / 4095 (nguong bat >= %u, tat <= %u)\n",
                      unsigned(aoRaw), unsigned(Config::SMOKE_ON), unsigned(Config::SMOKE_OFF));
        if (aoRaw >= Config::SMOKE_ON) {
            Serial.println("     -> Gia tri vuot nguong bao dong! Kiem tra khi gas hoac tang SMOKE_ON trong config.h.");
        }
    }
    delay(2000);
}
