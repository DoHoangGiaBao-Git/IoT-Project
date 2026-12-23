"""Generate the browser sketch from current sources: python sensor-node/tools/export_wokwi.py."""
from pathlib import Path
import shutil

root = Path(__file__).resolve().parents[1]      # sensor-node/
common = root.parent / "common"                 # giao thuc ESP-NOW dung chung
output = root / "simulation" / "wokwi"
output.mkdir(parents=True, exist_ok=True)
chunks = ["// Generated from project sources. Do not edit this copy.\n#define WOKWI_SIMULATION\n"]
sources = [
    root / "include/config.h",
    common / "fire_protocol.h",
    root / "include/sensor_data.h",
    root / "include/alarm_logic.h",
    root / "include/radio.h",
    root / "src/radio.cpp",
    root / "src/main.cpp",
]
for path in sources:
    lines = path.read_text(encoding="utf-8").splitlines()
    lines = [line for line in lines if line != "#pragma once" and not line.startswith('#include "')]
    chunks.append("\n// " + path.relative_to(root.parent).as_posix() + "\n" + "\n".join(lines) + "\n")
(output / "sketch.ino").write_text("\n".join(chunks), encoding="utf-8")
(output / "libraries.txt").write_text("DHT sensor library@1.4.6\nAdafruit Unified Sensor@1.1.15\n", encoding="utf-8")
shutil.copyfile(root / "diagram.json", output / "diagram.json")
print(f"Exported Wokwi browser files to {output}")
