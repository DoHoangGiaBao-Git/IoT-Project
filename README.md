# IoT Project — Actuator node

Branch `actuator_node`: firmware PlatformIO cho **ESP32-C3-DevKitM-1**, dùng **FreeRTOS** và **SG90** để điều khiển van nước mô hình, cửa thoát hiểm, cửa sổ, còi và LED.

## Cấu trúc

- `platformio.ini`: cấu hình build ESP32-C3.
- `actuator-node/src/`: entry `main.cpp`, các task FreeRTOS và adapter ESP-NOW.
- `actuator-node/include/`: cấu hình GPIO, logic, driver servo và giao thức.
- `tests/`: runner kiểm tra logic trên host.

Xem [hướng dẫn actuator](actuator-node/README.md) để đấu nối, chỉnh hành trình SG90, cấu hình central và thử nghiệm.

## Build và nạp

Mở thư mục chứa `platformio.ini` trong VS Code với PlatformIO, hoặc chạy:

```sh
pio run -e actuator_c3
pio run -e actuator_c3 --target upload
pio device monitor -e actuator_c3
```

Build bản self-test không khởi tạo PWM/radio:

```sh
pio run -e actuator_c3_selftest
```

Mặc định radio tắt khi chưa cấu hình MAC central. Có thể thử qua Serial 115200 bằng `ALARM`, `RESET`, `STATUS`. Cấp nguồn 5 V riêng phù hợp cho SG90, nối chung GND với ESP32.

Code central được quản lý trên branch `central_node`, không thuộc bản build actuator. Chưa xác minh firmware trên phần cứng thực tế.
