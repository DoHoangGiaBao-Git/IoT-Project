# Sensor node — ESP32-C3 + DHT11 + MQ2 + FreeRTOS

Theo sơ đồ: đọc nhiệt độ (DHT11) và khói/gas (MQ2) → phát hiện nguy cơ cháy → bật còi/LED tại chỗ → gửi báo cáo về central qua ESP-NOW. Phát hiện mất điện lưới và báo về central.

## FreeRTOS

| Task | Priority / stack | Công việc |
| --- | --- | --- |
| `sensor` | 1 / 3072 byte | Đọc DHT11 + MQ2 mỗi 2 giây |
| `alarm` | 2 / 3072 byte | Đánh giá ngưỡng (có hysteresis), đọc chân mất điện, điều khiển LED/còi |
| `radio` | 1 / 4096 byte | Khởi tạo Wi-Fi/ESP-NOW và gửi `SensorReport` về central |

Ba task trao đổi bằng queue 1 phần tử (`xQueueOverwrite`), luôn giữ dữ liệu mới nhất, không chia sẻ biến. Radio lỗi hoặc chậm không làm chậm còi/LED tại chỗ.

## Đấu dây (ESP32-C3-DevKitM-1)

| Thiết bị | GPIO | Ghi chú |
| --- | --- | --- |
| MQ2 DO | 0 | Mặc định đọc digital: LOW = có gas. **DO ra gần 5 V lúc bình thường: phải hạ áp** (xem dưới) |
| Mất điện | 3 | LOW = mất điện lưới, INPUT_PULLUP. Thử bằng công tắc xuống GND |
| DHT11 DATA | 4 | Điện trở kéo lên 10 kΩ lên 3V3 nếu module không có sẵn |
| Còi thụ động KY-006 | 7 | Chân S. Phát PWM 2 kHz qua LEDC kênh 0 (`BUZZER_HZ`); chân giữa (+) vào 3V3, chân − vào GND |
| LED cảnh báo | 10 | Qua điện trở 220–330 Ω xuống GND |
| Chọn pin | -1 | Chưa lắp. Cần mạch UPS/power mux tự chuyển nguồn |

Tránh GPIO 2/8/9 (strapping), 12–17 (flash), 18/19 (USB), 20/21 (UART0). `static_assert` trong `config.h` sẽ báo lỗi khi build nếu chọn sai chân.

### MQ2 chế độ digital (mặc định, `MQ2_DIGITAL = true`)

Module MQ2 tự so sánh nồng độ gas với ngưỡng chỉnh bằng **biến trở xanh** trên module: vượt ngưỡng thì DO kéo xuống LOW và đèn DO-LED trên module sáng. ESP32 chỉ đọc mức logic, không cần hiệu chỉnh số trong code.

Module cấp 5 V có điện trở kéo DO lên 5 V, nên phải hạ áp bằng **điện trở xuống GND** đặt ngay tại GPIO0:

```
MQ2 DO ──┬────────────► GPIO0
         └──[10kΩ]──[10kΩ]── GND      (2 điện trở nối tiếp = 20kΩ)
```

Điện trở kéo lên trên module (thường 10 kΩ) và 20 kΩ này tạo thành cầu chia, DO lúc không có gas còn khoảng 3.3 V. Vì giá trị trên module mỗi loại một khác, **đo trước khi cắm vào ESP32**: cấp 5 V cho MQ2, không có gas, đo điểm nối giữa DO và 20 kΩ so với GND:

| Đo được | Làm gì |
| --- | --- |
| 2.6 – 3.3 V | Đúng, cắm vào GPIO0 |
| Trên 3.3 V | Thêm điện trở 10 kΩ nối tiếp giữa DO và điểm nối |
| Dưới 2.6 V | Dùng 3 điện trở 10 kΩ nối tiếp (30 kΩ) xuống GND |

Chỉnh ngưỡng: đợi MQ2 nóng ~1–2 phút trong không khí sạch, vặn biến trở tới khi DO-LED vừa tắt, rồi vặn thêm một chút về phía tắt. Xì gas bật lửa (không đánh lửa) gần cảm biến thì DO-LED phải sáng.

Serial in `MQ2=OK` hoặc `MQ2=GAS`. Gói ESP-NOW gửi `smokeRaw = 1` khi có gas, `0` khi không; central nên dùng cờ `kSmoke`.

### MQ2 chế độ analog (`MQ2_DIGITAL = false`)

Nối AO qua cầu chia 10 kΩ / 10 kΩ vào GPIO0 (phải là ADC1, GPIO 0–4, vì ADC2 không dùng được khi bật Wi-Fi). Ngưỡng `SMOKE_ON` = 2000 / `SMOKE_OFF` = 1700 (raw ADC), phải hiệu chỉnh trên phần cứng thật.

Ngưỡng nhiệt mặc định: ≥ 45 °C bật / ≤ 40 °C tắt (DHT11 chỉ đo tới 50 °C). MQ2 cần làm nóng 60 giây sau khi cấp nguồn; trong thời gian này code bỏ qua MQ2.

## ESP-NOW

Trong `include/config.h`:

- `CENTRAL_MAC`: station MAC của central. Để toàn 0 thì radio tắt, cảnh báo tại chỗ vẫn chạy.
- `WIFI_CHANNEL`: cùng kênh với central (central đang nối router nào thì theo kênh router đó).
- `NODE_ID`: mỗi sensor node một số khác nhau.

Gói `SensorReport` 14 byte định nghĩa trong `../common/fire_protocol.h`, gửi mỗi 2 giây (đóng vai heartbeat) và **gửi ngay** khi trạng thái cảnh báo hoặc mất điện thay đổi. Central dùng `fireproto::decodeSensorReport()` để đọc; `seq` tăng dần giúp central bỏ gói cũ/lặp.

## Build

Từ thư mục `sensor-node/`:

```sh
pio run -e sensor_c3
pio run -e sensor_c3 --target upload
pio device monitor -e sensor_c3
```

Mô phỏng Wokwi: `pio run -e wokwi` rồi mở `wokwi.toml` bằng extension Wokwi (dùng DHT22 vì Wokwi không có DHT11). Bản cho trình duyệt: `python tools/export_wokwi.py`.

Chưa thử trên phần cứng thật.
