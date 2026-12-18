#include <Arduino.h>
#include "central_radio.h"
#include "thingsboard.h"

constexpr char kWifiSsid[] = "UET-Wifi-Office-Free 2.4Ghz";
constexpr char kWifiPassword[] = "";
constexpr char kThingsBoardHost[] = "thingsboard.cloud";
constexpr char kThingsBoardToken[] = "f14b6nplkmzpg0yrcdz3";

void setup() {
    Serial.begin(115200);

    if (!thingsboard::begin(kWifiSsid, kWifiPassword,
                            kThingsBoardHost, kThingsBoardToken)) {
        Serial.println("Wi-Fi connection failed; check SSID/password");
        return;
    }

    Serial.printf("Central station MAC: %s, Wi-Fi channel: %u\n",
                  WiFi.macAddress().c_str(), WiFi.channel());

    if (!central_radio::begin(WiFi.channel())) {
        Serial.println("ESP-NOW initialization failed");
        return;
    }

    Serial.println("ESP-NOW ready");
}

void loop() {
    thingsboard::loop();
    central_radio::Message message;

    if (central_radio::receive(message)) {
        if (!thingsboard::publish(message))
            Serial.println("ThingsBoard publish failed; MQTT will retry");

        if (message.type == fireproto::PacketType::SensorReport) {
            Serial.printf("Sensor %u: temp %.1f C, smoke %u, flags 0x%02X\n",
                          message.sensor.nodeId,
                          message.sensor.tempDeciC / 10.0f,
                          message.sensor.smokeRaw,
                          message.sensor.flags);
            if (message.sensor.flags & fireproto::flag::kAlarm)
                central_radio::sendCommandToAll(fireproto::CommandCode::Alarm);
        } else if (message.type == fireproto::PacketType::ActuatorStatus) {
            Serial.printf("Actuator %u: flags 0x%02X\n",
                          message.actuator.nodeId,
                          message.actuator.flags);
        }
    }

    delay(10);
}
