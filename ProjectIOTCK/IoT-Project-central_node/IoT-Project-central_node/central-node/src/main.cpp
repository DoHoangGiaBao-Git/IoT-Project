#include <Arduino.h>
#include "central_radio.h"
#include "thingsboard.h"
#include "zalo_notify.h"

constexpr char kWifiSsid[] = "Lam";
constexpr char kWifiPassword[] = "tikitaka";
constexpr char kThingsBoardHost[] = "thingsboard.cloud";
constexpr char kThingsBoardToken[] = "Gi0e2oQNxfakEMsefTry";

// -1 lets any sensor node trigger the alarm; set a node ID to select one.
constexpr int kAlarmSensorNodeId = -1;

// Set these to the Zalo Bot token and destination chat ID.
constexpr char kZaloBotToken[] = "2698690678649407442:cqmmsTeptArWUTHWXLHFExIAGppThnsikuadtrvJPxJdpgRPaoaRLMIdmTXiidBA";
constexpr char kZaloChatId[] = "zgr-a3c29d5b1e37f769ae26";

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

    // Initialize Zalo notification
    zalo::Config zaloConfig;
    zaloConfig.botToken = kZaloBotToken;
    zaloConfig.chatId = kZaloChatId;

    if (zalo::begin(zaloConfig)) {
        if (zalo::isReady()) {
            zalo::sendTest();
        } else {
            Serial.println("Zalo: Waiting for a message to discover the chat ID");
        }
    } else {
        Serial.println("Zalo notification initialization failed");
    }
}

void loop() {
    thingsboard::loop();
    zalo::loop();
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

            // Check for alarm condition and send Zalo notification
            if ((message.sensor.flags & fireproto::flag::kAlarm) &&
                (kAlarmSensorNodeId < 0 ||
                 message.sensor.nodeId ==
                     static_cast<uint16_t>(kAlarmSensorNodeId))) {
                central_radio::sendCommandToAll(fireproto::CommandCode::Alarm);

                // Send Zalo alarm notification
                zalo::AlarmMessage alarmMsg;
                alarmMsg.sensorNodeId = message.sensor.nodeId;
                alarmMsg.tempC = message.sensor.tempDeciC / 10.0f;
                alarmMsg.smokeRaw = message.sensor.smokeRaw;
                alarmMsg.tempValid = (message.sensor.flags & fireproto::flag::kTempValid) != 0;
                alarmMsg.highTemp = (message.sensor.flags & fireproto::flag::kHighTemp) != 0;
                alarmMsg.smoke = (message.sensor.flags & fireproto::flag::kSmoke) != 0;

                if (zalo::isReady()) {
                    zalo::sendAlarm(alarmMsg);
                } else {
                    Serial.println("Zalo: Not ready, skipping alarm notification");
                }
            }
        } else if (message.type == fireproto::PacketType::ActuatorStatus) {
            Serial.printf("Actuator %u: flags 0x%02X\n",
                          message.actuator.nodeId,
                          message.actuator.flags);
        }
    }

    delay(10);
}
