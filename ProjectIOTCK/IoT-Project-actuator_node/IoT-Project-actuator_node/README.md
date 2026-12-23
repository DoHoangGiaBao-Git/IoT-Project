# IoT Project — Hệ thống báo cháy ESP32-C3

Mỗi node là **một project PlatformIO riêng trong thư mục riêng**, nên các nhánh không sửa chung file và merge vào `main` không bị conflict.

```text
IoT-Project/
├── common/
│   └── fire_protocol.h   # Định dạng gói ESP-NOW dùng chung cho mọi node
├── actuator-node/        # Branch actuator_node: SG90 van/cửa/cửa sổ, còi, LED
│   ├── platformio.ini
│   ├── src/  include/  tests/
├── sensor-node/          # Branch sensor_node: DHT11 + MQ2, gửi báo cáo về central
│   ├── platformio.ini
│   └── src/  include/
└── central-node/         # Branch central_node
```

## Build một node

Mở **thư mục của node** (ví dụ `actuator-node/`) trong VS Code với PlatformIO, hoặc chạy từ thư mục đó:

```sh
cd actuator-node
pio run
pio run --target upload
pio device monitor
```

Các node include `common/` qua `build_flags = -I../common`, nên giữ nguyên vị trí thư mục `common/` ở gốc repo.

## ESP-NOW

Xem chú thích đầu file [common/fire_protocol.h](common/fire_protocol.h). Tóm tắt:

| Gói | Chiều | Kích thước |
| --- | --- | --- |
| Command (ALARM/RESET/STATUS) | Central → Actuator | 8 byte |
| ActuatorStatus | Actuator → Central | 10 byte |
| SensorReport | Sensor → Central | 14 byte |

Mọi node phải cùng kênh Wi-Fi với central (`kWifiChannel`) và cấu hình MAC station của central (`kCentralMac`).

Chi tiết từng node: [actuator-node/README.md](actuator-node/README.md).
