# Central node setup

The central ESP32 receives sensor reports over ESP-NOW, publishes them to
ThingsBoard, and can notify a Zalo bot when an alarm is triggered.

## Select which sensor triggers the alarm

Set `kAlarmSensorNodeId` in `src/main.cpp`:

```cpp
constexpr int kAlarmSensorNodeId = -1; // Any sensor
```

Keep `-1` to let any sensor trigger the actuators and Zalo notification. Set it
to a sensor's configured node ID (for example, `2`) to accept alarms only from
that node. Other sensor reports are still logged and published to ThingsBoard.

## Configure Zalo

This firmware sends text messages through the Universal Arduino Zalo Bot
library. You need a bot token and the destination chat ID.

1. Create a bot in the Zalo Bot Platform and obtain its bot token.
2. Set `kZaloBotToken` in `src/main.cpp`, leave `kZaloChatId` empty, then
   build and upload the central node.
3. Send a message to the bot and read the reported chat ID in the serial
   monitor at 115200 baud. Set that value in `kZaloChatId` and upload again.
   The firmware then sends a test message at startup and sensor-specific
   messages when an alarm is raised.

Do not commit or share the bot token. If it has been exposed, regenerate it
before configuring the firmware. The library's ESP32 example disables TLS
certificate verification; this integration follows that setup, so use a
trusted certificate instead for production deployments. Every alarm
notification includes the sensor node ID that reported the fire.

## Build

Open `central-node/` in PlatformIO and run:

```sh
pio run -e esp32dev
pio run -e esp32dev -t upload
pio device monitor -b 115200
```

The central node connects to Wi-Fi before starting ESP-NOW. Sensor and actuator
nodes must use the same Wi-Fi channel as the central node.
