#include <Arduino.h>
#include <DHT.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <math.h>

#include "alarm_logic.h"
#include "radio.h"

#ifdef WOKWI_SIMULATION
static DHT dht(Config::DHT_PIN, DHT22);  // Wokwi chi co DHT22.
#else
static DHT dht(Config::DHT_PIN, DHT11);
#endif
static QueueHandle_t readingsQueue;  // sensorTask -> alarmTask
static QueueHandle_t radioQueue;     // alarmTask -> radioTask

static void setBuzzer(bool active) {
    // Coi thu dong (KY-006 tren mach that, piezo tren Wokwi): can xung PWM, muc HIGH co dinh khong keu.
    static bool previous = false;
    if (active == previous) return;
    ledcWrite(Config::BUZZER_CHANNEL, active ? (1u << (Config::BUZZER_RESOLUTION - 1)) : 0);
    previous = active;
}

static void writeOptional(int pin, bool active) {
    if (pin >= 0) digitalWrite(pin, active ? HIGH : LOW);
}

static void sensorTask(void*) {
    TickType_t lastWake = xTaskGetTickCount();
    const uint32_t startedAt = millis();
    for (;;) {
        SensorReading reading{};
        reading.temperatureC = dht.readTemperature();
        reading.temperatureValid = isfinite(reading.temperatureC);
        if (Config::MQ2_DIGITAL)
            reading.smokeRaw = digitalRead(Config::MQ2_PIN) == LOW ? 1 : 0;  // DO: LOW = co gas.
        else
            reading.smokeRaw = analogRead(Config::MQ2_PIN);
        reading.uptimeMs = millis();
        reading.smokeReady = (reading.uptimeMs - startedAt >= Config::MQ2_WARMUP_MS);
        // Queue 1 phan tu: luon giu mau moi nhat, khong tich tu mau cu.
        xQueueOverwrite(readingsQueue, &reading);
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(Config::SAMPLE_MS));
    }
}

// Task duy nhat so huu state canh bao, LED, coi va chan chon pin.
static void alarmTask(void*) {
    AlarmState state;
    SensorReading last{};
    DebouncedInput power;
    bool fault = true;
    bool sentAlarm = false, sentPower = false;
    uint32_t lastSampleMs = millis();
    for (;;) {
        bool send = false;
        SensorReading reading{};
        if (xQueueReceive(readingsQueue, &reading, pdMS_TO_TICKS(Config::ALARM_PERIOD_MS)) == pdTRUE) {
            last = reading;
            lastSampleMs = reading.uptimeMs;
            state = evaluateAlarm(reading, state);
            fault = !reading.temperatureValid || !reading.smokeReady;
            send = true;  // Moi mau (2 s) cung la heartbeat gui central.
        }

        const uint32_t now = millis();
        const bool powerFailed =
            power.update(digitalRead(Config::POWER_FAIL_PIN) == LOW, now, Config::DEBOUNCE_MS);
        // Gui ngay khi canh bao/nguon doi, khong cho mau DHT tiep theo.
        if (state.active() != sentAlarm || powerFailed != sentPower) send = true;

        const bool stale = (now - lastSampleMs >= Config::STALE_MS);
        // Co nguy co: LED sang + coi lien tuc. Khoi dong/loi: LED nhap nhay.
        const bool blink = ((now / Config::FAULT_BLINK_MS) % 2) != 0;
        digitalWrite(Config::LED_PIN, state.active() || ((fault || stale) && blink));
        setBuzzer(state.active());
        writeOptional(Config::BATTERY_SELECT_PIN, powerFailed);

        if (send) {
            char smoke[8];
            if (Config::MQ2_DIGITAL) snprintf(smoke, sizeof(smoke), "%s", last.smokeRaw ? "GAS" : "OK");
            else snprintf(smoke, sizeof(smoke), "%u", static_cast<unsigned>(last.smokeRaw));
            Serial.printf("T=%.1f C | MQ2=%s | DHT=%s | MQ2=%s | POWER=%s | ALARM=%s\n",
                          last.temperatureC, smoke,
                          last.temperatureValid ? "OK" : "ERROR",
                          last.smokeReady ? "READY" : "WARMUP",
                          powerFailed ? "BATTERY" : "MAINS",
                          state.active() ? "ON" : "OFF");
            const fireproto::SensorReport report = makeReport(last, state, powerFailed);
            // Radio cham/loi khong duoc chan task nay: chi giu ban tin moi nhat.
            xQueueOverwrite(radioQueue, &report);
            sentAlarm = state.active();
            sentPower = powerFailed;
        }
    }
}

static void radioTask(void*) {
    // Khoi tao Wi-Fi o day de setup() va canh bao tai cho khong phai cho radio.
    beginRadio();
    for (;;) {
        fireproto::SensorReport report;
        if (xQueueReceive(radioQueue, &report, portMAX_DELAY) == pdTRUE) sendSensorReport(report);
    }
}

static void startupFailure() {
    Serial.println("ERROR: Khong tao duoc queue/task. Restart sau 1 giay.");
    delay(1000);
    ESP.restart();
    for (;;) { delay(1000); }
}

void setup() {
    Serial.begin(115200);
    pinMode(Config::LED_PIN, OUTPUT);
    digitalWrite(Config::LED_PIN, LOW);
    ledcSetup(Config::BUZZER_CHANNEL, Config::BUZZER_HZ, Config::BUZZER_RESOLUTION);
    ledcAttachPin(Config::BUZZER_PIN, Config::BUZZER_CHANNEL);
    ledcWrite(Config::BUZZER_CHANNEL, 0);
    if (Config::BATTERY_SELECT_PIN >= 0) {
        digitalWrite(Config::BATTERY_SELECT_PIN, LOW);
        pinMode(Config::BATTERY_SELECT_PIN, OUTPUT);
    }
    pinMode(Config::POWER_FAIL_PIN, INPUT_PULLUP);
    // Module MQ2 da co dien tro keo len tren DO, khong bat pull-up noi.
    pinMode(Config::MQ2_PIN, INPUT);
    if (!Config::MQ2_DIGITAL) {
        analogReadResolution(12);
        analogSetPinAttenuation(Config::MQ2_PIN, ADC_11db);
    }
    dht.begin();

    readingsQueue = xQueueCreate(1, sizeof(SensorReading));
    radioQueue = xQueueCreate(1, sizeof(fireproto::SensorReport));
    if (readingsQueue == nullptr || radioQueue == nullptr) startupFailure();
    if (xTaskCreate(alarmTask, "alarm", 3072, nullptr, 2, nullptr) != pdPASS) startupFailure();
    if (xTaskCreate(sensorTask, "sensor", 3072, nullptr, 1, nullptr) != pdPASS) startupFailure();
    if (xTaskCreate(radioTask, "radio", 4096, nullptr, 1, nullptr) != pdPASS) startupFailure();
    Serial.println("READY sensor ESP32-C3 | DHT11 + MQ2 | ESP-NOW -> central");
}

void loop() {
    // Cong viec da duoc xu ly trong ba task FreeRTOS.
    vTaskDelete(nullptr);
}
