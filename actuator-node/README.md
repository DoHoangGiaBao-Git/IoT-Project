# Actuator node — ESP32-C3 + SG90 + FreeRTOS

Firmware theo sơ đồ: giám sát → nhận cảnh báo → mở van phun nước, cửa thoát hiểm và cửa sổ, bật còi/LED → giữ trạng thái chờ cập nhật. Mất điện được xử lý độc lập trong mọi trạng thái.

Mặc định **3 SG90** cho van mô hình, cửa và cửa sổ. Nếu sprinkler là bơm/relay, đổi `kSprinklerUsesServo = false` trong `config.h`. SG90 quay van mô hình, không tự bơm nước.

## Cấu trúc

```text
actuator-node/
├── src/
│   ├── main.cpp            # setup/loop, task và queue FreeRTOS
│   └── radio.cpp           # Adapter ESP-NOW
├── include/
│   ├── commands.h          # API đưa lệnh vào queue
│   ├── config.h            # GPIO, servo, chu kỳ, MAC và ID
│   ├── logic.h             # State, luật ALARM/RESET và debounce
│   ├── motion.h            # Tính bước servo và PWM
│   ├── outputs.h           # Driver SG90, relay tùy chọn, còi/LED
│   ├── protocol.h          # Parser Serial
│   ├── radio.h             # API radio
│   ├── radio_protocol.h    # Ánh xạ gói ESP-NOW chung (common/fire_protocol.h) sang State/Command
│   └── self_test.h         # Kiểm tra logic dùng chung host/board
├── tests/logic_test.cpp    # Runner self-test trên máy tính
├── platformio.ini
└── README.md
```

Đây là project PlatformIO dùng Arduino framework, nên vẫn có `setup()`/`loop()` trong `src/main.cpp`, không cần file `.ino` hay wrapper. Cấu trúc tương tự branch sensor: entry/task trong `src/`, cấu hình và module tái sử dụng trong `include/`. Logic và tính chuyển động độc lập Arduino/FreeRTOS để dễ kiểm tra.

`platformio.ini` nằm trong `actuator-node/`. Mở thư mục `actuator-node/` trong PlatformIO. Header giao thức chung được lấy từ `../common` qua `build_flags`.

## FreeRTOS và trạng thái

| Task | Priority / stack | Công việc |
| --- | --- | --- |
| `act-input` | 1 / 3072 byte | Đọc nút/nguồn mỗi 10 ms, debounce 40 ms |
| `act-comm` | 1 / 4096 byte | Serial, ESP-NOW và in log mỗi 10 ms |
| `act-control` | 2 / 4096 byte | Sở hữu state/đầu ra, cập nhật mỗi 20 ms |

Ba task dùng `vTaskDelayUntil()`, không ghim sang core 1 vì C3 chỉ có một core. Không chờ servo bằng `delay()`. Chỉ controller ghi đầu ra khi chạy.

- Boot: van/cửa đóng, còi/LED tắt. ALARM từ nút, Serial hoặc central sẽ giữ latch.
- ALARM: servo tiến về vị trí mở; còi/LED bật 700 ms, tắt 500 ms. Lặp ALARM không khởi động lại nhịp. Mất liên lạc không tự tắt alarm.
- RESET: xóa latch, đóng van/cửa theo mô hình. Chặn reset nếu nút ALARM đang giữ hoặc có cạnh ALARM mới cùng chu kỳ. Hai nút cùng đến: ALARM ưu tiên. Command queue xử lý theo FIFO.
- Mất điện: cập nhật yêu cầu dùng pin, không xóa alarm. Nguồn chính trở lại cũng không xóa alarm.

Input snapshot queue dài 1 dùng `xQueueOverwrite()`; bộ đếm nút giữ sự kiện nhấn ngắn khi snapshot bị ghi đè. Command queue dài 16; `submitCommand()` không chờ, trả false khi đầy/chưa khởi tạo/lệnh sai; không gọi từ ISR. Không chia sẻ state trực tiếp giữa các task.

Controller gửi log qua report queue dài 32, không chờ UART; log có thể bị bỏ khi quá tải. Callback Wi-Fi chỉ lọc MAC/độ dài rồi chép gói vào RX queue dài 8, không log/điều khiển tải. Mỗi lượt giao tiếp xử lý tối đa 8 lệnh radio, 64 byte Serial, 32 bản tin log.

Lỗi tạo queue/task/PWM lúc boot: yêu cầu đầu ra khẩn cấp và chờ restart thủ công; lỗi PWM vẫn có thể khiến servo không hoạt động. Alarm latch nằm trong RAM, mất khi reboot/mất toàn bộ nguồn. Chưa có feedback cơ khí hoặc watchdog đảm bảo cơ cấu đã chạy.

## GPIO và SG90

Mặc định **ESP32-C3-DevKitM-1**, Serial UART0 qua USB-UART. Nếu C3 SuperMini, cần chọn đúng board/cấu hình USB thực tế.

| Thiết bị | GPIO | Kết nối |
| --- | --- | --- |
| Nút ALARM | 0 | Nút xuống GND, INPUT_PULLUP |
| Nút RESET | 1 | Nút xuống GND, INPUT_PULLUP |
| Mất điện | 3 | LOW = mất điện; công tắc xuống GND để thử |
| SG90 van nước / relay tùy chọn | 4 | PWM; chế độ relay mặc định kích HIGH |
| SG90 cửa thoát hiểm | 5 | PWM |
| SG90 cửa sổ | 6 | PWM |
| Buzzer | 7 | Còi thụ động KY-006 (mặc định): chân S → GPIO7, chân giữa (+) → 3V3, chân − → GND; PWM 2 kHz (`kBuzzerHz`). Còi chủ động: `kPassiveBuzzer = false` |
| LED cảnh báo | 10 | Qua điện trở 220–330 Ω, xuống GND |
| Chọn pin / LED pin / LED van | -1 | Tùy chọn, chưa bố trí GPIO |

Cấu hình tránh GPIO2/8/9 (strapping), 12–17 (flash), 18/19 (USB), 20/21 (UART0). Static assert chặn GPIO trùng/ngoài nhóm hỗ trợ. [Datasheet ESP32-C3](https://documentation.espressif.com/esp32-c3_datasheet_en.pdf).

SG90: đỏ → nguồn 5 V riêng đủ dòng khi cả ba servo chạy, nâu/đen → GND, cam/vàng → GPIO. Nối chung GND nguồn servo và ESP32, thêm lọc nguồn phù hợp. Không cấp servo từ 3V3. Relay/bơm/còi công suất cần driver phù hợp.

`kDoorServo`, `kWindowServo`, `kSprinklerServo` có dạng `{pin, channel, closedUs, openUs, stepUs}`. Mặc định đóng 1000 µs, mở 2000 µs, bước 50 µs/20 ms (~400 ms/hành trình). Hiệu chỉnh theo SG90/cơ khí; không đảm bảo góc 0°/90°. Đảo closedUs/openUs nếu lắp ngược. Thử không tải trước để tránh ép vào chặn cơ khí. Boot gửi ngay vị trí đóng; ramp áp dụng cho chuyển động sau đó. Tiếp tục PWM để giữ vị trí.

LEDC 50 Hz/14 bit: servo channel 0/1 dùng timer 0, channel 2 dùng timer 1; buzzer channel 4 dùng timer 2 để không đổi tần số servo (mặc định `kPassiveBuzzer = true`; còi chủ động thì dùng digitalWrite). Không cần ESP32Servo.

Chuyển pin cần **power mux/UPS tự chuyển nguồn** cho cả MCU và tải. `kBatterySelect = -1` mặc định chỉ ghi nhận yêu cầu dùng pin; nếu mạch có chân điều khiển, bố trí lại GPIO và cấu hình cực tính. Firmware không thay thế mạch chuyển nguồn và chưa xác nhận pin thực sự cấp điện. Tín hiệu mất điện phải cách ly/đổi mức về 3.3 V, không nối điện lưới vào GPIO.

## Build và Serial

Từ thư mục `actuator-node/`:

```sh
pio run -e actuator_c3
pio run -e actuator_c3 --target upload
pio device monitor -e actuator_c3
```

Windows thiếu pio trong PATH: dùng `& "$env:USERPROFILE/.platformio/penv/Scripts/pio.exe"` thay pio. Thêm upload_port/monitor_port = COMx khi cần.

Platform khóa espressif32 @ 7.1.3, Arduino-ESP32 2.0.17. WiFi/ESP-NOW/LEDC/FreeRTOS có sẵn. Nâng core 3.x cần đổi API LEDC/callback ESP-NOW.

Serial 115200, kết thúc LF/CRLF, không phân biệt hoa thường: `ALARM`, `RESET`, `STATUS`. Dòng tối đa 31 byte; dòng tràn/có NUL/sai lệnh bị loại. Không dùng String/parser chờ timeout. STATUS tự in khi thay đổi và mỗi 5 giây. OPEN/ON là **trạng thái yêu cầu**, chưa có cảm biến xác nhận cửa mở/nước chảy.

## ESP-NOW với central

Đặt `kCentralMac` bằng **station MAC của central**, `kWifiChannel` cùng kênh central, `kNodeId` riêng cho từng actuator. MAC toàn 0 mặc định: radio tắt, nút/Serial vẫn chạy. Radio chỉ bật khi kEnableEspNow = true và MAC hợp lệ. Nếu central kết nối Wi-Fi, ESP-NOW phải cùng kênh AP. [Hướng dẫn Espressif](https://docs.espressif.com/projects/esp-idf/en/v4.4.1/esp32c3/api-reference/network/esp_now.html).

Gói đúng 8 byte, central gửi unicast đến station MAC actuator (in RADIO READY):

| Byte | Giá trị |
| --- | --- |
| 0–1 | ASCII F, A (46 41 hex) |
| 2 | Version 1 |
| 3 | Loại command 1 |
| 4–5 | ID node little-endian |
| 6 | 1 ALARM / 2 RESET / 3 STATUS |
| 7 | Reserved 0 |

ALARM node 1: `46 41 01 01 01 00 01 00`. Central dùng `fireproto::encodeCommand()` trong `common/fire_protocol.h`; không truyền thẳng struct C++.

**Phản hồi về central:** actuator thêm central làm peer và gửi gói `ActuatorStatus` 10 byte (`46 41 01 02 <node LE> <flags> 00 <seq LE>`; flags bit0 = alarm, bit1 = mất điện) mỗi khi trạng thái đổi, sau mỗi lệnh ALARM/RESET/STATUS và heartbeat 5 giây. Central dùng `fireproto::decodeActuatorStatus()` để biết lệnh đã được thực hiện chưa; không nhận được heartbeat quá ~15 giây nghĩa là mất liên lạc. Gửi không thành công (central không ACK tầng MAC) được đếm và in `RADIO WARN`.

Giao thức v1 **chưa có mã hóa hoặc xác thực mật mã**; lọc MAC không phải bảo mật. Lệnh Command chưa có sequence nên central không nên retry RESET cũ sau ALARM mới. Chưa thử liên node trên board thật.

## Kiểm tra

Host có C++11 compiler:

```sh
g++ -std=c++11 -Wall -Wextra -Werror -I../common tests/logic_test.cpp -o .pio/host-tests/logic_test
.pio/host-tests/logic_test
```

Hoặc nạp self-test:

```sh
pio run -e actuator_c3_selftest --target upload
pio device monitor -e actuator_c3_selftest
```

Self-test kiểm tra logic/parser/servo/gói radio và in PASS/FAIL, **không khởi tạo PWM/radio**. Nạp lại actuator_c3 sau test. Các ca gồm latch/reset, ưu tiên ALARM nút, nguồn độc lập, snapshot counter, debounce/tràn millis, CRLF/overflow/NUL, bước servo hai chiều/không vượt đích, định dạng/ID gói radio.

Thử tại bàn: boot → ALARM → giữ nút ALARM và RESET (bị chặn) → thả nút và RESET; quan sát ba servo/còi/LED. Đóng GPIO3 xuống GND trước/trong alarm; nguồn trở lại không tự xóa alarm. Đo PWM, hiệu chỉnh hành trình, thử nguồn với ba tải và thử UPS riêng.

Đây là mô hình học tập, chưa kiểm chứng trên phần cứng. Tự đóng cửa khi RESET phục vụ mô hình; triển khai thực tế cần cơ cấu cửa thoát hiểm, feedback, nguồn và quy trình reset phù hợp.
