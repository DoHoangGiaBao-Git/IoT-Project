# Ket qua mo phong

Seed = 2026

## A1. So lan coi bat/tat moi gio
| sigma | nguong don | 40/39 | 40/38 |
|---|---|---|---|
| 0.1 | 111.5 | 2.4 | 0.7 |
| 0.2 | 179.2 | 10.4 | 1.0 |
| 0.3 | 285.1 | 56.2 | 1.3 |
| 0.5 | 534.1 | 240.7 | 13.7 |
| 0.75 | 673.1 | 426.0 | 94.2 |
| 1.0 | 769.0 | 541.4 | 202.5 |
| 1.5 | 816.1 | 660.2 | 404.9 |

Do phan giai 1 C, sigma 0.3: {'single': 593.6, 'hyst1': 593.6, 'hyst2': 13.3}

## A2. Thoi gian phat hien (s)
- flaming_temp_only: median 70, p90 155, phat hien trong 30 phut 100.0%
- flaming_proposed: median 26, p90 38, phat hien trong 30 phut 100.0%
- smolder_temp_only: median inf, p90 inf, phat hien trong 30 phut 46.1%
- smolder_proposed: median 105, p90 166, phat hien trong 30 phut 100.0%

## B. Do tre vong canh bao (ms)
- espnow: median 27.9, p95 2027.6, p99 2043.9, <=1s 90.20%, <=5s 99.92%, <=10s 100.00%
- espnow_retry: median 27.8, p95 50.8, p99 63.9, <=1s 100.00%, <=5s 100.00%, <=10s 100.00%
- cloud: median 444.2, p95 816.4, p99 5032.6, <=1s 96.46%, <=5s 99.00%, <=10s 99.01%
- cloud_no_outage: median 441.8, p95 762.2, p99 1436.6, <=1s 97.56%, <=5s 100.00%, <=10s 100.00%

## B2. P(nhan lenh trong 1 s) theo ty le mat goi
- loss 0%: ESP-NOW 100.00%, ESP-NOW+retry 100.00%, cloud 98.45%
- loss 5%: ESP-NOW 90.22%, ESP-NOW+retry 100.00%, cloud 88.81%
- loss 10%: ESP-NOW 81.00%, ESP-NOW+retry 100.00%, cloud 79.72%
- loss 20%: ESP-NOW 63.78%, ESP-NOW+retry 99.69%, cloud 62.77%
- loss 30%: ESP-NOW 49.35%, ESP-NOW+retry 98.42%, cloud 48.36%
- loss 40%: ESP-NOW 35.90%, ESP-NOW+retry 95.31%, cloud 35.88%
- loss 50%: ESP-NOW 25.39%, ESP-NOW+retry 88.18%, cloud 24.82%
