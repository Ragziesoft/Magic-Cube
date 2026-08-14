# 🧊 MagicCube ESP32/ESP8266

An implementation of the Aqara MagicCube using ESP32/ESP8266-based smart IoT cube with gesture recognition, orientation detection, and Home Assistant integration via MQTT.

---

## ✨ Features

- **9 gesture/action types** — boot, shake, tap, flip, rotate (CW/CCW), vibration, idle, and heartbeat
- **6-face orientation detection** using MPU6050 IMU (top, bottom, left, right, front, back)
- **Deep sleep power management** — wakes on vibration (EXT0) or a 5-minute timer fallback
- **Low-power heartbeat wake** — on a routine timer wake (no vibration trigger), skips the full gesture-sensing window and just reports a status heartbeat to save power
- **Battery monitoring** with voltage/percentage reporting and a critical-voltage cutoff (below 2.8V, WiFi/MQTT are skipped and the device sleeps immediately)
- **Home Assistant MQTT integration** — plug-and-play sensor support
- **Reliability safeguards** — task watchdog (30s), WiFi/MQTT connection retries, MPU init/read retries

---

## 🔌 Hardware

| Component | GPIO/Interface | Purpose |
|-----------|-----------------|---------|
| ESP32 DevKit (30-pin) | — | Main controller |
| MPU6050 (GY-521) | I2C (SDA 21, SCL 22) | 6-axis IMU — gesture & orientation |
| SW-420 Vibration Sensor | GPIO 33 | Knock/vibration detection & wake source |
| Battery Monitor | GPIO 35 (ADC) | LiPo voltage sensing (0.6875 divider ratio) |
| LiPo Battery (3.7V, 500–2000mAh) | — | Power source |
| TP4056 Charger Module | — | Battery charging & protection |

**Enclosure:** 60×60×60mm cube (3D printable STL available)

---

## 📡 MQTT

| Topic | Direction | Description |
|-------|-----------|-------------|
| `home/magiccube/status` | Publish | Sensor data & detected actions |

> Note: earlier drafts of this project planned a `home/magiccube/command` topic for remote reset/sleep/status commands. That handler isn't wired up in the current firmware — only status publishing is implemented.

### Payload Example
```json
{
  "action": "shake",
  "face": "top",
  "battery_voltage": 4.28,
  "battery_percentage": 100,
  "pitch": 12.34,
  "roll": 45.67,
  "x": -0.12,
  "y": 0.34,
  "z": 9.81,
  "rssi": -45,
  "boot_count": 6,
  "cube_status": "active"
}
```

---

## 🎮 Supported Actions

| Action | Trigger |
|--------|---------|
| `boot` | Power on / wake from sleep |
| `shake` | 3 shakes > 20 m/s² within 500ms |
| `flip` | Tilt rate > 100°/s on X/Y gyro axes |
| `rotate_clockwise` | Sustained Z-axis spin > 150°/s, accumulating 45°+ |
| `rotate_counterclockwise` | Sustained Z-axis spin > 150°/s, accumulating 45°+ (opposite direction) |
| `tap` | Sudden acceleration change > 12 m/s² |
| `vibration` | Hardware vibration sensor (GPIO 33), 200ms debounce |
| `idle` | End of the 5s active window on a gesture-sensing wake |
| `heartbeat` | End of a routine timer wake (gesture window skipped) |

---

## 🏠 Home Assistant

Sensor entities can be built from the published JSON on `home/magiccube/status` (face, action, battery, RSSI, pitch/roll, etc.) to drive automations such as:

- Toggle lights on shake
- Brightness/volume control via rotation
- Scene switching by face orientation

---

## ⚡ Power

| Mode | Behavior |
|------|----------|
| Active | Continuous sensor polling (50ms) for up to 5 seconds per gesture-triggered wake |
| Active (timer wake) | Skips the gesture window, publishes a single `heartbeat` reading |
| Critical battery (≤2.8V) | Skips WiFi/MQTT entirely, sleeps immediately |
| Deep Sleep | Wakes on vibration (EXT0, GPIO 33) or a 5-minute timer fallback |

---

## 🛠️ Getting Started

1. Wire components per the schematic in the full documentation
2. Flash firmware via Arduino IDE over USB (no OTA — the cube's brief active window before deep sleep doesn't leave time for a wireless flash)
3. Update `secrets.h` with your WiFi and MQTT credentials
4. Add the MQTT sensor config to Home Assistant
5. Place the cube and start automating!

---

## 📄 License

MIT License — free for personal and commercial use.

---

**Firmware Version:** 1.0 | **Author:** Raghu
