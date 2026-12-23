"""Mo phong Monte-Carlo cho he thong bao chay IoT (Nhom 9, ELT3244).

Chi dung thu vien chuan Python 3 (khong can numpy/matplotlib).
Chay:   python simulation/fire_sim.py
Ket qua: simulation/results/  (bieu do .svg + results.json + summary.md)

Hai phan mo phong:
  A. Thuat toan phat hien (port dung logic evaluateAlarm() trong
     sensor-node/include/alarm_logic.h) so voi nguong don chi dung nhiet do.
  B. Kien truc truyen thong: vong canh bao cuc bo qua ESP-NOW (de xuat)
     so voi vong canh bao di qua cloud (Wi-Fi + MQTT + may chu).

Moi tham so ve kenh truyen, Internet va dam chay la GIA THIET (xem PARAMS);
thay bang so do thuc te cua nhom roi chay lai de cap nhat ket qua.
"""

from __future__ import annotations

import json
import math
import random
import statistics
from dataclasses import dataclass
from pathlib import Path

OUT = Path(__file__).resolve().parent / "results"
SEED = 2026

# ---------------------------------------------------------------------------
# Tham so. Gia tri firmware lay tu config.h; con lai la gia thiet mo phong.
# ---------------------------------------------------------------------------
PARAMS = {
    # Firmware (sensor-node/include/config.h, actuator-node/include/config.h)
    "sample_s": 2.0,            # SAMPLE_MS
    "temp_on": 40.0,            # TEMP_ON_C
    "temp_off": 39.0,           # TEMP_OFF_C
    "central_poll_ms": 10.0,    # delay(10) trong loop() cua central
    "act_comm_ms": 10.0,        # kCommunicationPeriodMs
    "act_control_ms": 20.0,     # kControlPeriodMs
    # Cam bien (gia thiet theo datasheet DHT11: do phan giai 0.1-1 C, sai so +-2 C)
    "dht_resolution": 0.1,
    "dht_bias_max": 1.0,        # sai lech co dinh moi cam bien ~ U(-b, b)
    "dht_fail_p": 0.02,         # xac suat 1 lan doc loi (nan)
    # ESP-NOW (gia thiet, phong thi nghiem)
    "espnow_hop_median_ms": 3.0,
    "espnow_hop_sigma": 0.5,    # do lech logarit (phan bo log-chuan)
    "espnow_loss": 0.05,        # xac suat mat goi moi chang (sau khi MAC da tu gui lai)
    "retry_ms": 20.0,           # de xuat: cho 20 ms roi gui lai khi callback bao that bai
    "retries": 3,               # de xuat: toi da 3 lan gui lai
    # Duong cloud (gia thiet: may chu dat o nuoc ngoai)
    "wifi_hop_median_ms": 6.0,
    "internet_oneway_median_ms": 120.0,
    "internet_sigma": 0.35,
    "cloud_proc_median_ms": 150.0,
    "cloud_proc_sigma": 0.6,
    "tcp_rto_ms": 1000.0,       # thoi gian cho truyen lai TCP khi mat goi
    "internet_loss": 0.01,      # mat goi tren duong Internet, moi chieu
    "internet_availability": 0.99,
    "outage_mean_s": 600.0,     # thoi gian mat Internet trung binh khi su co
    "mqtt_reconnect_s": 5.0,    # chu ky thu ket noi lai (thingsboard.h)
    # Kich ban chay (gia thiet)
    "ambient_c": 28.0,
    "flaming_rate": (0.05, 0.30),     # C/s tai vi tri cam bien
    "flaming_smoke_s": (10.0, 40.0),  # tu luc chay toi khi DO cua MQ2 keo LOW
    "smolder_rate": (0.002, 0.010),
    "smolder_smoke_s": (30.0, 180.0),
    "horizon_s": 1800.0,              # quan sat toi da 30 phut
}


# ---------------------------------------------------------------------------
# A. Thuat toan phat hien
# ---------------------------------------------------------------------------
@dataclass
class AlarmState:
    high_temp: bool = False
    smoke: bool = False

    def active(self) -> bool:
        return self.high_temp or self.smoke


def evaluate_alarm(temp, temp_valid, smoke_do, state, t_on, t_off):
    """Ban Python cua evaluateAlarm() (che do MQ2 digital)."""
    if temp_valid:
        if temp >= t_on:
            state.high_temp = True
        elif temp <= t_off:
            state.high_temp = False
    state.smoke = smoke_do
    return state


def dht_read(rng, true_t, bias, sigma, res, fail_p):
    if rng.random() < fail_p:
        return None
    v = true_t + bias + rng.gauss(0.0, sigma)
    return round(v / res) * res


def chattering(rng, sigma, res, methods, runs=200, hours=1.0):
    """So lan coi bat/tat moi gio khi nhiet do phong dao dong quanh nguong."""
    p = PARAMS
    n = int(hours * 3600 / p["sample_s"])
    counts = {m: [] for m in methods}
    false_on = {m: [] for m in methods}
    for _ in range(runs):
        bias = rng.uniform(-0.3, 0.3)
        phase = rng.uniform(0, 2 * math.pi)
        st = {m: AlarmState() for m in methods}
        prev = {m: False for m in methods}
        tog = {m: 0 for m in methods}
        on = {m: 0 for m in methods}
        for k in range(n):
            t = k * p["sample_s"]
            true_t = 39.5 + 0.3 * math.sin(2 * math.pi * t / 900 + phase)
            r = dht_read(rng, true_t, bias, sigma, res, p["dht_fail_p"])
            for m, (t_on, t_off) in methods.items():
                s = evaluate_alarm(r if r is not None else 0.0, r is not None,
                                   False, st[m], t_on, t_off)
                a = s.active()
                tog[m] += a != prev[m]
                on[m] += a
                prev[m] = a
        for m in methods:
            counts[m].append(tog[m] / hours)
            false_on[m].append(on[m] / n)
    return ({m: statistics.mean(v) for m, v in counts.items()},
            {m: statistics.mean(v) for m, v in false_on.items()})


def detection_delay(rng, scenario, use_smoke, runs=4000):
    """Thoi gian tu luc bat dau chay toi luc he thong bat bao dong (giay)."""
    p = PARAMS
    lo_r, hi_r = p[f"{scenario}_rate"]
    lo_s, hi_s = p[f"{scenario}_smoke_s"]
    out = []
    for _ in range(runs):
        rate = rng.uniform(lo_r, hi_r)
        t_smoke = rng.uniform(lo_s, hi_s)
        bias = rng.uniform(-p["dht_bias_max"], p["dht_bias_max"])
        t = rng.uniform(0, p["sample_s"])  # pha lay mau ngau nhien
        st = AlarmState()
        found = math.inf
        while t <= p["horizon_s"]:
            r = dht_read(rng, p["ambient_c"] + rate * t, bias, 0.3,
                         p["dht_resolution"], p["dht_fail_p"])
            smoke = use_smoke and t >= t_smoke
            st = evaluate_alarm(r if r is not None else 0.0, r is not None,
                                smoke, st, p["temp_on"], p["temp_off"])
            if st.active():
                found = t
                break
            t += p["sample_s"]
        out.append(found)
    return out


# ---------------------------------------------------------------------------
# B. Kien truc truyen thong: do tre tu luc sensor quyet dinh bao dong
#    toi luc actuator nhan lenh ALARM.
# ---------------------------------------------------------------------------
def lognorm(rng, median, sigma):
    return median * math.exp(rng.gauss(0.0, sigma))


def _espnow_hop(rng, loss, retries):
    """Mot chang ESP-NOW. Tra ve (thanh_cong, thoi_gian_ms).
    retries > 0: khi callback gui bao that bai, gui lai sau retry_ms (de xuat)."""
    p = PARAMS
    t = 0.0
    for attempt in range(retries + 1):
        t += lognorm(rng, p["espnow_hop_median_ms"], p["espnow_hop_sigma"])
        if rng.random() >= loss:
            return True, t
        if attempt < retries:
            t += p["retry_ms"]
    return False, t


def espnow_path(rng, loss, retries=0):
    """Sensor -> Central -> Actuator.
    Firmware hien tai (retries=0): mat goi thi sensor gui lai o mau ke tiep (2 s);
    central gui ALARM moi lan nhan bao cao co co Alarm.
    De xuat (retries>0): them gui lai nhanh o tang ung dung khi callback bao loi."""
    p = PARAMS
    t = 0.0
    for _ in range(1000):
        ok1, d1 = _espnow_hop(rng, loss, retries)
        if ok1:
            ok2, d2 = _espnow_hop(rng, loss, retries)
            if ok2:
                return (t + d1 + rng.uniform(0, p["central_poll_ms"]) + d2
                        + rng.uniform(0, p["act_comm_ms"])
                        + rng.uniform(0, p["act_control_ms"]))
        t += p["sample_s"] * 1000.0
    return math.inf


def internet_leg(rng, loss):
    p = PARAMS
    d = lognorm(rng, p["internet_oneway_median_ms"], p["internet_sigma"])
    while rng.random() < loss:  # TCP truyen lai
        d += p["tcp_rto_ms"]
    return d


def cloud_path(rng, availability, loss):
    """Sensor -> Wi-Fi -> Internet -> cloud (rule engine) -> Internet -> Wi-Fi -> Actuator."""
    p = PARAMS
    t = 0.0
    if rng.random() > availability:  # su kien roi dung luc mat Internet
        outage = rng.expovariate(1.0 / p["outage_mean_s"])
        # sau khi co mang, MQTT ket noi lai o chu ky thu ket noi ke tiep
        t += (outage + rng.uniform(0, p["mqtt_reconnect_s"])) * 1000.0
    t += lognorm(rng, p["wifi_hop_median_ms"], 0.5)
    t += internet_leg(rng, loss)
    t += lognorm(rng, p["cloud_proc_median_ms"], p["cloud_proc_sigma"])
    t += internet_leg(rng, loss)
    t += lognorm(rng, p["wifi_hop_median_ms"], 0.5)
    t += rng.uniform(0, p["act_comm_ms"]) + rng.uniform(0, p["act_control_ms"])
    return t


def pct(values, q):
    v = sorted(values)
    i = min(len(v) - 1, max(0, int(round(q * (len(v) - 1)))))
    return v[i]


def frac_within(values, limit):
    return sum(1 for x in values if x <= limit) / len(values)


# ---------------------------------------------------------------------------
# Bieu do SVG toi gian (de chen vao Word, khong can thu vien ngoai)
# ---------------------------------------------------------------------------
FONT = "Times New Roman"
COLORS = ["#1f4e9a", "#c0392b", "#2e7d32", "#7a4fa0"]
DASH = ["", "6 4", "2 3", "8 3 2 3"]


def _ticks(lo, hi, n=5):
    span = hi - lo
    step = 10 ** math.floor(math.log10(span / n))
    for m in (1, 2, 2.5, 5, 10):
        if span / (step * m) <= n:
            step *= m
            break
    start = math.ceil(lo / step) * step
    out, v = [], start
    while v <= hi + 1e-9:
        out.append(round(v, 10))
        v += step
    return out


def _fmt(v):
    if abs(v) >= 1000 and v == int(v):
        return f"{int(v):,}".replace(",", ".")
    if v == int(v):
        return str(int(v))
    return f"{v:g}".replace(".", ",")


def svg_lines(path, series, xlabel, ylabel, xlog=False, xlim=None, ylim=None,
              legend_pos="br", w=520, h=340):
    ml, mr, mt, mb = 64, 34, 14, 52
    pw, ph = w - ml - mr, h - mt - mb
    xs = [x for _, pts in series for x, _ in pts if not xlog or x > 0]
    ys = [y for _, pts in series for _, y in pts]
    x0, x1 = xlim or (min(xs), max(xs))
    y0, y1 = ylim or (min(ys), max(ys))
    fx = (lambda x: (math.log10(x) - math.log10(x0)) / (math.log10(x1) - math.log10(x0))) if xlog \
        else (lambda x: (x - x0) / (x1 - x0))
    X = lambda x: ml + pw * fx(x)
    Y = lambda y: mt + ph * (1 - (y - y0) / (y1 - y0))
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" '
         f'font-family="{FONT}" font-size="13">',
         f'<rect width="{w}" height="{h}" fill="#ffffff"/>']
    xt = [10 ** k for k in range(int(math.floor(math.log10(x0))), int(math.ceil(math.log10(x1))) + 1)
          if x0 <= 10 ** k <= x1] if xlog else _ticks(x0, x1)
    for v in xt:
        o.append(f'<line x1="{X(v):.1f}" y1="{mt}" x2="{X(v):.1f}" y2="{mt + ph}" stroke="#e3e3e3"/>')
        o.append(f'<text x="{X(v):.1f}" y="{mt + ph + 17}" text-anchor="middle">{_fmt(v)}</text>')
    for v in _ticks(y0, y1):
        o.append(f'<line x1="{ml}" y1="{Y(v):.1f}" x2="{ml + pw}" y2="{Y(v):.1f}" stroke="#e3e3e3"/>')
        o.append(f'<text x="{ml - 6}" y="{Y(v) + 4:.1f}" text-anchor="end">{_fmt(v)}</text>')
    o.append(f'<rect x="{ml}" y="{mt}" width="{pw}" height="{ph}" fill="none" stroke="#333"/>')
    for i, (name, pts) in enumerate(series):
        d = " ".join(f'{"M" if j == 0 else "L"}{X(x):.1f} {Y(y):.1f}'
                     for j, (x, y) in enumerate(p for p in pts if not xlog or p[0] > 0))
        dash = f' stroke-dasharray="{DASH[i]}"' if DASH[i] else ""
        o.append(f'<path d="{d}" fill="none" stroke="{COLORS[i]}" stroke-width="2.2"{dash}/>')
    lx = ml + 12 if legend_pos.endswith("l") else ml + pw - 210
    ly = mt + 12 if legend_pos.startswith("t") else mt + ph - 12 - 20 * len(series)
    o.append(f'<rect x="{lx - 6}" y="{ly - 4}" width="206" height="{20 * len(series) + 6}" '
             f'fill="#ffffff" stroke="#999"/>')
    for i, (name, _) in enumerate(series):
        yy = ly + 10 + 20 * i
        dash = f' stroke-dasharray="{DASH[i]}"' if DASH[i] else ""
        o.append(f'<line x1="{lx}" y1="{yy}" x2="{lx + 28}" y2="{yy}" stroke="{COLORS[i]}" '
                 f'stroke-width="2.2"{dash}/>')
        o.append(f'<text x="{lx + 34}" y="{yy + 4}">{name}</text>')
    o.append(f'<text x="{ml + pw / 2}" y="{h - 10}" text-anchor="middle">{xlabel}</text>')
    o.append(f'<text transform="translate(16 {mt + ph / 2}) rotate(-90)" text-anchor="middle">{ylabel}</text>')
    o.append("</svg>")
    path.write_text("\n".join(o), encoding="utf-8")


def svg_bars(path, groups, names, ylabel, ylim, w=520, h=320, labels_fmt="{:.0f}"):
    ml, mr, mt, mb = 64, 16, 44, 44
    pw, ph = w - ml - mr, h - mt - mb
    y0, y1 = ylim
    Y = lambda y: mt + ph * (1 - (min(y, y1) - y0) / (y1 - y0))
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" '
         f'font-family="{FONT}" font-size="13">', f'<rect width="{w}" height="{h}" fill="#ffffff"/>']
    for v in _ticks(y0, y1):
        o.append(f'<line x1="{ml}" y1="{Y(v):.1f}" x2="{ml + pw}" y2="{Y(v):.1f}" stroke="#e3e3e3"/>')
        o.append(f'<text x="{ml - 6}" y="{Y(v) + 4:.1f}" text-anchor="end">{_fmt(v)}</text>')
    gw = pw / len(groups)
    bw = gw * 0.7 / len(names)
    for gi, (gname, vals) in enumerate(groups):
        gx = ml + gi * gw + gw * 0.15
        for si, v in enumerate(vals):
            x = gx + si * bw
            top = Y(v)
            o.append(f'<rect x="{x:.1f}" y="{top:.1f}" width="{bw - 4:.1f}" height="{mt + ph - top:.1f}" '
                     f'fill="{COLORS[si]}"/>')
            capped = v >= y1
            lab = "&gt; 30 phút" if capped else labels_fmt.format(v).replace(".", ",")
            ty, fill = (top + 18, "#ffffff") if capped else (top - 5, "#000000")
            o.append(f'<text x="{x + (bw - 4) / 2:.1f}" y="{ty:.1f}" text-anchor="middle" '
                     f'font-size="12" fill="{fill}">{lab}</text>')
        o.append(f'<text x="{ml + gi * gw + gw / 2:.1f}" y="{mt + ph + 18}" text-anchor="middle">{gname}</text>')
    o.append(f'<rect x="{ml}" y="{mt}" width="{pw}" height="{ph}" fill="none" stroke="#333"/>')
    lx = ml + 10
    for i, n in enumerate(names):
        o.append(f'<rect x="{lx}" y="{12}" width="14" height="12" fill="{COLORS[i]}"/>')
        o.append(f'<text x="{lx + 19}" y="{22}">{n}</text>')
        lx += 19 + 7.2 * len(n) + 18
    o.append(f'<text transform="translate(16 {mt + ph / 2}) rotate(-90)" text-anchor="middle">{ylabel}</text>')
    o.append("</svg>")
    path.write_text("\n".join(o), encoding="utf-8")


# ---------------------------------------------------------------------------
def main():
    OUT.mkdir(parents=True, exist_ok=True)
    rng = random.Random(SEED)
    p = PARAMS
    res = {"params": {k: list(v) if isinstance(v, tuple) else v for k, v in p.items()}, "seed": SEED}

    # A1. Bat/tat lien tuc quanh nguong
    methods = {"single": (40.0, 40.0 - 1e-9), "hyst1": (40.0, 39.0), "hyst2": (40.0, 38.0)}
    sigmas = [0.1, 0.2, 0.3, 0.5, 0.75, 1.0, 1.5]
    chat = {m: [] for m in methods}
    for s in sigmas:
        c, _ = chattering(rng, s, p["dht_resolution"], methods, runs=60)
        for m in methods:
            chat[m].append(c[m])
    c_res1, _ = chattering(rng, 0.3, 1.0, methods, runs=60)
    res["chattering"] = {"sigma": sigmas, **chat, "res1_sigma0.3": c_res1}
    svg_lines(OUT / "fig_chattering.svg",
              [("Ngưỡng đơn 40 °C", list(zip(sigmas, chat["single"]))),
               ("Vùng trễ 40/39 °C (hiện tại)", list(zip(sigmas, chat["hyst1"]))),
               ("Vùng trễ 40/38 °C", list(zip(sigmas, chat["hyst2"])))],
              "Độ lệch chuẩn nhiễu đo σ (°C)", "Số lần còi bật/tắt mỗi giờ",
              xlim=(0.1, 1.5), ylim=(0, max(chat["single"]) * 1.08), legend_pos="tl")

    # A2. Thoi gian phat hien
    det = {}
    for sc in ("flaming", "smolder"):
        for name, smoke in (("temp_only", False), ("proposed", True)):
            d = detection_delay(rng, sc, smoke)
            det[f"{sc}_{name}"] = {
                "median_s": pct(d, 0.5), "p90_s": pct(d, 0.9),
                "detected_30min": frac_within(d, p["horizon_s"]),
            }
    res["detection"] = det
    cap = p["horizon_s"] / 60
    groups = [("Cháy bùng", [det["flaming_temp_only"]["median_s"] / 60, det["flaming_proposed"]["median_s"] / 60]),
              ("Cháy âm ỉ", [min(det["smolder_temp_only"]["median_s"] / 60, cap),
                             det["smolder_proposed"]["median_s"] / 60])]
    svg_bars(OUT / "fig_detection.svg", groups, ["Chỉ nhiệt độ (ngưỡng đơn)", "Đề xuất: nhiệt độ + khói"],
             "Thời gian phát hiện, trung vị (phút)", (0, cap), labels_fmt="{:.1f}")

    # B. Do tre vong canh bao
    N = 50000
    esp = [espnow_path(rng, p["espnow_loss"]) for _ in range(N)]
    espr = [espnow_path(rng, p["espnow_loss"], p["retries"]) for _ in range(N)]
    cld = [cloud_path(rng, p["internet_availability"], p["internet_loss"]) for _ in range(N)]
    cld_up = [cloud_path(rng, 1.0, p["internet_loss"]) for _ in range(N)]
    lat = {}
    for name, v in (("espnow", esp), ("espnow_retry", espr), ("cloud", cld), ("cloud_no_outage", cld_up)):
        lat[name] = {"median_ms": pct(v, 0.5), "p95_ms": pct(v, 0.95), "p99_ms": pct(v, 0.99),
                     "within_1s": frac_within(v, 1000), "within_5s": frac_within(v, 5000),
                     "within_10s": frac_within(v, 10000)}
    res["latency"] = lat

    def cdf(v, xs):
        s = sorted(v)
        out, j = [], 0
        for x in xs:
            while j < len(s) and s[j] <= x:
                j += 1
            out.append((x, j / len(s)))
        return out
    xs = [10 ** (k / 40) for k in range(0, 40 * 6 + 1)]  # 1 ms .. 1000 s
    svg_lines(OUT / "fig_latency_cdf.svg",
              [("ESP-NOW + gửi lại (đề xuất)", cdf(espr, xs)),
               ("ESP-NOW (firmware hiện tại)", cdf(esp, xs)),
               ("Cloud (Internet ổn định)", cdf(cld_up, xs)),
               ("Cloud (khả dụng 99%)", cdf(cld, xs))],
              "Độ trễ từ lúc phát hiện tới lúc actuator nhận lệnh (ms)", "Hàm phân bố tích lũy (CDF)",
              xlog=True, xlim=(1, 1e6), ylim=(0, 1), legend_pos="br")

    # B2. Do ben vung theo ty le mat goi
    losses = [0.0, 0.05, 0.1, 0.2, 0.3, 0.4, 0.5]
    rob = {"espnow": [], "espnow_retry": [], "cloud": []}
    for L in losses:
        rob["espnow"].append(frac_within([espnow_path(rng, L) for _ in range(20000)], 1000))
        rob["espnow_retry"].append(frac_within([espnow_path(rng, L, p["retries"]) for _ in range(20000)], 1000))
        rob["cloud"].append(frac_within([cloud_path(rng, p["internet_availability"], L)
                                         for _ in range(20000)], 1000))
    res["robustness"] = {"loss": losses, "deadline_ms": 1000, **rob}
    svg_lines(OUT / "fig_loss.svg",
              [("ESP-NOW + gửi lại (đề xuất)", [(L * 100, r) for L, r in zip(losses, rob["espnow_retry"])]),
               ("ESP-NOW (firmware hiện tại)", [(L * 100, r) for L, r in zip(losses, rob["espnow"])]),
               ("Cloud (khả dụng 99%)", [(L * 100, r) for L, r in zip(losses, rob["cloud"])])],
              "Tỉ lệ mất gói mỗi chặng/chiều (%)", "Xác suất actuator nhận lệnh trong 1 s",
              xlim=(0, 50), ylim=(0, 1), legend_pos="bl")

    (OUT / "results.json").write_text(json.dumps(res, indent=2, ensure_ascii=False), encoding="utf-8")

    lines = ["# Ket qua mo phong", "", f"Seed = {SEED}", "", "## A1. So lan coi bat/tat moi gio",
             "| sigma | nguong don | 40/39 | 40/38 |", "|---|---|---|---|"]
    for i, s in enumerate(sigmas):
        lines.append(f"| {s} | {chat['single'][i]:.1f} | {chat['hyst1'][i]:.1f} | {chat['hyst2'][i]:.1f} |")
    lines += ["", f"Do phan giai 1 C, sigma 0.3: {c_res1}", "", "## A2. Thoi gian phat hien (s)"]
    for k, v in det.items():
        lines.append(f"- {k}: median {v['median_s']:.0f}, p90 {v['p90_s']:.0f}, "
                     f"phat hien trong 30 phut {v['detected_30min'] * 100:.1f}%")
    lines += ["", "## B. Do tre vong canh bao (ms)"]
    for k, v in lat.items():
        lines.append(f"- {k}: median {v['median_ms']:.1f}, p95 {v['p95_ms']:.1f}, p99 {v['p99_ms']:.1f}, "
                     f"<=1s {v['within_1s'] * 100:.2f}%, <=5s {v['within_5s'] * 100:.2f}%, "
                     f"<=10s {v['within_10s'] * 100:.2f}%")
    lines += ["", "## B2. P(nhan lenh trong 1 s) theo ty le mat goi"]
    for i, L in enumerate(losses):
        lines.append(f"- loss {L * 100:.0f}%: ESP-NOW {rob['espnow'][i] * 100:.2f}%, "
                     f"ESP-NOW+retry {rob['espnow_retry'][i] * 100:.2f}%, cloud {rob['cloud'][i] * 100:.2f}%")
    (OUT / "summary.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
