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
| MQ2 AO | 0 | ADC1. **AO ra tới 5 V: phải chia áp xuống ≤ 2.5 V** (ví dụ 10 kΩ / 10 kΩ) |
| Mất điện | 3 | LOW = mất điện lưới, INPUT_PULLUP. Thử bằng công tắc xuống GND |
| DHT11 DATA | 4 | Điện trở kéo lên 10 kΩ lên 3V3 nếu module không có sẵn |
| Buzzer chủ động | 7 | HIGH = kêu |
| LED cảnh báo | 10 | Qua điện trở 220–330 Ω xuống GND |
| Chọn pin | -1 | Chưa lắp. Cần mạch UPS/power mux tự chuyển nguồn |

Tránh GPIO 2/8/9 (strapping), 12–17 (flash), 18/19 (USB), 20/21 (UART0). `static_assert` trong `config.h` sẽ báo lỗi khi build nếu chọn sai chân. MQ2 phải dùng ADC1 (GPIO 0–4) vì ADC2 không dùng được khi bật Wi-Fi.

Ngưỡng mặc định: nhiệt ≥ 45 °C bật / ≤ 40 °C tắt (DHT11 chỉ đo tới 50 °C); MQ2 raw ≥ 2000 bật / ≤ 1700 tắt. **Phải hiệu chỉnh lại MQ2 trên phần cứng thật** vì raw ADC phụ thuộc mạch chia áp. MQ2 cần làm nóng 60 giây sau khi cấp nguồn.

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
