# Hệ thống báo cháy IoT không dây tối giản

Bài tập lớn học phần **IoT và ứng dụng (ELT3244_1)**, Trường Đại học Công nghệ, ĐHQGHN.
Giảng viên: PGS.TS. Đinh Thị Thái Mai

**Nhóm 9**

| Họ tên | Mã sinh viên |
| --- | --- |
| Nguyễn Việt Hoàng | 23020815 |
| Đỗ Hoàng Gia Bảo | 23020783 |
| Ngô Tùng Lâm | 23021855 |

## Giới thiệu đề tài

Hệ thống báo cháy cho nhà ở dân dụng và chung cư mini, gồm ba loại nút dùng ESP32:

- **Nút cảm biến** đo nhiệt độ (DHT11) và phát hiện khói/khí gas (MQ-2), bật còi và LED tại chỗ.
- **Nút trung tâm** nhận báo cáo, ra lệnh báo động, gửi dữ liệu lên ThingsBoard và nhắn tin qua Zalo.
- **Nút chấp hành** mở cửa thoát hiểm bằng servo SG90, bật còi và LED.

```text
Nút cảm biến ──ESP-NOW──► Nút trung tâm ──ESP-NOW──► Nút chấp hành
                               │
                               ├──Wi-Fi, MQTT───► ThingsBoard
                               └──Wi-Fi, HTTPS──► Zalo
```

Hệ thống báo động khi nhiệt độ từ 40 °C trở lên hoặc khi MQ-2 phát hiện khói/khí gas. Lệnh báo động đi trực tiếp giữa các nút qua ESP-NOW, không qua máy chủ. Khi đang chạy mà mất Internet, còi và cửa vẫn hoạt động; chỉ mất phần theo dõi từ xa và tin nhắn.

## Mã nguồn nằm ở các nhánh

Nhánh `main` chỉ chứa phần giới thiệu này. Mã nguồn của mỗi nút nằm ở một nhánh riêng:

| Nhánh | Nội dung | Thư mục chính |
| --- | --- | --- |
| [`sensor_node`](https://github.com/DoHoangGiaBao-Git/IoT-Project/tree/sensor_node) | Firmware nút cảm biến | [`sensor-node/`](https://github.com/DoHoangGiaBao-Git/IoT-Project/tree/sensor_node/sensor-node) |
| [`central_node`](https://github.com/DoHoangGiaBao-Git/IoT-Project/tree/central_node) | Firmware nút trung tâm, kết nối ThingsBoard và Zalo | [`central-node/`](https://github.com/DoHoangGiaBao-Git/IoT-Project/tree/central_node/central-node) |
| [`actuator_node`](https://github.com/DoHoangGiaBao-Git/IoT-Project/tree/actuator_node) | Firmware nút chấp hành | [`actuator-node/`](https://github.com/DoHoangGiaBao-Git/IoT-Project/tree/actuator_node/actuator-node) |
| [`actuator_node`](https://github.com/DoHoangGiaBao-Git/IoT-Project/tree/actuator_node) | Mô phỏng Monte-Carlo độ trễ và thời gian phát hiện cháy | [`simulation/`](https://github.com/DoHoangGiaBao-Git/IoT-Project/tree/actuator_node/simulation) |

Để xem mã nguồn, bấm vào liên kết trong bảng hoặc chọn nhánh ở góc trên bên trái trang GitHub. Mỗi thư mục nút có README riêng.

Ba nút dùng chung định dạng gói tin ESP-NOW trong [`common/fire_protocol.h`](https://github.com/DoHoangGiaBao-Git/IoT-Project/blob/sensor_node/common/fire_protocol.h), có ở nhánh `sensor_node` và `actuator_node`.

## Tải và biên dịch

Mỗi nút là một project [PlatformIO](https://platformio.org/). Ví dụ với nút cảm biến:

```sh
git clone -b sensor_node https://github.com/DoHoangGiaBao-Git/IoT-Project.git
cd IoT-Project/sensor-node
pio run
```

Với nút chấp hành, thay bằng nhánh `actuator_node` và thư mục `actuator-node`.

Nhánh `central_node` không kèm thư mục `common/`, nên cần lấy thêm từ nhánh `sensor_node`:

```sh
git clone -b central_node https://github.com/DoHoangGiaBao-Git/IoT-Project.git IoT-Project-central
cd IoT-Project-central
git checkout origin/sensor_node -- common
cd central-node
pio run
```

Chạy mô phỏng (chỉ cần Python 3), từ thư mục gốc của nhánh `actuator_node`:

```sh
python simulation/fire_sim.py
```
