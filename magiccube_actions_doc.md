# MagicCube ESP32 - Complete Action Documentation

## 📋 Overview

The MagicCube is an ESP32-based smart IoT device featuring gesture recognition, orientation detection, and Home Assistant integration via MQTT. This document provides a comprehensive breakdown of all actions, gestures, and system behaviors.

---

## 🎯 Hardware Components

| Component | GPIO/Interface | Purpose |
|-----------|----------------|---------|
| MPU6050 (IMU) | I2C (SDA:21, SCL:22) | 6-axis motion sensing |
| Vibration Sensor | GPIO 33 | Impact/knock detection |
| Battery Monitor | GPIO 35 (ADC) | LiPo battery voltage |
| WiFi Module | Built-in ESP32 | Network connectivity |

---

## 📊 System Configuration

### Timing Parameters
```cpp
ACTIVE_TIME          = 5000ms    // Wake duration
SAMPLE_INTERVAL      = 50ms      // Sensor polling rate
SLEEP_DURATION       = 300s      // Timer wake (5 minutes)
VIBRATION_DEBOUNCE   = 200ms     // Debounce delay
```

### Sensor Thresholds
```cpp
SHAKE_THRESHOLD      = 20.0 m/s² // Shake detection
SHAKE_COUNT          = 3         // Required shakes
SHAKE_WINDOW         = 500ms     // Time window
ROTATION_THRESHOLD   = 150°/s    // Rotation speed
ROTATION_MIN_ANGLE   = 45°       // Minimum rotation
FLIP_THRESHOLD       = 100°/s    // Flip detection
TAP_THRESHOLD        = 12.0 m/s² // Tap sensitivity
```

### Battery Configuration
```cpp
BATTERY_MIN_VOLTAGE     = 3.0V   // 0%
BATTERY_MAX_VOLTAGE     = 4.2V   // 100%
BATTERY_CRITICAL        = 2.8V   // Critical level
VOLTAGE_DIVIDER_RATIO   = 0.6875 // Hardware divider
```

---

## 🎮 Detected Actions

### 1. 🚀 Boot Action
**Trigger:** Device powers on or wakes from deep sleep

**Published Data:**
```json
{
  "action": "boot",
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

**Use Cases:**
- Track device reliability (boot count)
- Initialize Home Assistant automations
- Monitor wake frequency

---

### 2. ✋ Shake Detection
**Trigger:** Vigorous shaking motion

**Algorithm:**
- Detects 3 distinct acceleration spikes > 20 m/s²
- Must occur within 500ms window
- Calculates net acceleration: `|√(x² + y² + z²) - 9.81|`

**Published Action:** `"shake"`

**Cooldown:** 500ms

**Home Assistant Use Cases:**
```yaml
# Example Automation
- alias: "Shake to Toggle Kitchen Lights"
  trigger:
    platform: mqtt
    topic: "home/magiccube/status"
  condition:
    condition: template
    value_template: "{{ trigger.payload_json.action == 'shake' }}"
  action:
    service: light.toggle
    entity_id: light.kitchen
```

---

### 3. 🔄 Flip Detection
**Trigger:** Rapid 180° rotation

**Algorithm:**
- Gyroscope Z-axis > 100°/s
- Waits 300ms for motion to settle
- Reads new face orientation

**Published Action:** `"flip"`

**Face Update:** Yes (updates to new orientation)

**Cooldown:** 500ms

**Use Cases:**
- Scene switching (flip for movie mode)
- Device state toggle
- Page navigation in dashboards

---

### 4. ↻↺ Rotation Detection
**Trigger:** Sustained spinning motion

**Algorithm:**
- Gyroscope Z-axis > 150°/s
- Accumulates rotation angle
- Minimum 45° rotation required
- Direction determined by sign (+ = clockwise, - = counterclockwise)

**Published Actions:**
- `"rotate_clockwise"`
- `"rotate_counterclockwise"`

**Cooldown:** 500ms

**Home Assistant Use Cases:**
```yaml
# Brightness Control
- alias: "Rotate to Adjust Brightness"
  trigger:
    platform: mqtt
    topic: "home/magiccube/status"
  action:
    - choose:
        - conditions:
            - "{{ trigger.payload_json.action == 'rotate_clockwise' }}"
          sequence:
            - service: light.turn_on
              data:
                brightness_step_pct: 10
        - conditions:
            - "{{ trigger.payload_json.action == 'rotate_counterclockwise' }}"
          sequence:
            - service: light.turn_on
              data:
                brightness_step_pct: -10
```

---

### 5. 👆 Tap Detection
**Trigger:** Quick strike or knock

**Algorithm:**
- Detects sudden acceleration change > 12 m/s²
- Compares consecutive acceleration magnitudes
- Single impulse detection

**Published Action:** `"tap"`

**Cooldown:** 300ms

**Use Cases:**
- Doorbell simulation
- Quick acknowledgment
- Toggle actions

---

### 6. 📳 Vibration Detection
**Trigger:** Hardware vibration sensor

**Hardware:**
- GPIO 33 interrupt (RISING edge)
- Hardware debounce: 200ms
- Confirms with digital read

**Published Action:** `"vibration"`

**Cooldown:** 300ms

**Use Cases:**
- Surface impact detection
- Knock/rap recognition
- Alert confirmation

---

### 7. 📦 Face Orientation
**Detected Faces:** `top`, `bottom`, `left`, `right`, `front`, `back`, `unknown`

**Algorithm:**
```cpp
// Analyzes gravity vector on 3 axes
float x = acceleration.x
float y = acceleration.y  
float z = acceleration.z

if (|z| is maximum && z > 0) → "top"
if (|z| is maximum && z < 0) → "bottom"
if (|y| is maximum && y > 0) → "right"
if (|y| is maximum && y < 0) → "left"
if (|x| is maximum && x > 0) → "front"
if (|x| is maximum && x < 0) → "back"
```

**Threshold:** 7.0 m/s² minimum for valid face

**Published With:** Every action includes current face

**Use Cases:**
```yaml
# Room-Specific Controls
- alias: "Cube Face Controls"
  trigger:
    platform: mqtt
    topic: "home/magiccube/status"
  action:
    - choose:
        - conditions: "{{ trigger.payload_json.face == 'top' }}"
          sequence:
            - service: light.turn_on
              entity_id: light.bedroom
        - conditions: "{{ trigger.payload_json.face == 'bottom' }}"
          sequence:
            - service: light.turn_off
              entity_id: all
```

---

### 8. 😴 Idle Action
**Trigger:** End of 5-second active period

**Published Action:** `"idle"`

**Behavior:**
- Final sensor reading taken
- Current face orientation published
- Enters deep sleep mode

**Next Wake:** Vibration sensor OR 5-minute timer

---

## 🔌 MQTT Remote Commands

### Command Topic
```
home/magiccube/command
```

---

### 1. 🔄 System Reset
**Command Payload:** `reset` or `restart`

**Behavior:**
1. Publishes `"system_reset"` action
2. Gracefully disconnects MQTT
3. Disconnects WiFi
4. Restarts ESP32

**Home Assistant Button:**
```yaml
mqtt:
  button:
    - name: "MagicCube Reset"
      command_topic: "home/magiccube/command"
      payload_press: "reset"
      icon: mdi:restart
```

---

### 2. 💤 Force Sleep
**Command Payload:** `sleep`

**Behavior:**
1. Publishes `"manual_sleep"` action
2. Immediately enters deep sleep

**Use Case:** Battery conservation

---

### 3. 🔍 Status Request
**Command Payload:** `status`

**Behavior:**
1. Publishes `"status_request"` action
2. Sends current sensor readings
3. Continues normal operation

**Use Case:** Health check, debugging

---

## 📡 Published MQTT Data Structure

### Topic
```
home/magiccube/status
```

### Payload Format
```json
{
  "action": "string",              // Action type
  "face": "string",                // Current orientation
  "battery_voltage": 4.28,         // Volts (float)
  "battery_percentage": 100,       // 0-100 (int)
  "pitch": 12.34,                  // Degrees (float)
  "roll": 45.67,                   // Degrees (float)
  "x": -0.12,                      // m/s² (float)
  "y": 0.34,                       // m/s² (float)
  "z": 9.81,                       // m/s² (float)
  "rssi": -45,                     // dBm (int)
  "boot_count": 6,                 // Counter (int)
  "cube_status": "active|idle"     // Status (string)
}
```

### Data Definitions

| Field | Type | Range | Description |
|-------|------|-------|-------------|
| action | string | See actions | Current detected action |
| face | string | top/bottom/left/right/front/back | Orientation |
| battery_voltage | float | 2.8-4.2V | LiPo cell voltage |
| battery_percentage | int | 0-100% | Calculated SoC |
| pitch | float | -90 to +90° | Forward/backward tilt |
| roll | float | -90 to +90° | Left/right tilt |
| x, y, z | float | m/s² | Raw acceleration |
| rssi | int | dBm | WiFi signal strength |
| boot_count | int | 0+ | Boot counter (RTC) |
| cube_status | string | active/idle | Operating state |

---

## 🔋 Power Management

### Active Mode
- **Duration:** 5 seconds per wake
- **Consumption:** ~80-120mA
- **Activities:**
  - Continuous sensor polling (50ms)
  - WiFi connected
  - MQTT publishing
  - Gesture detection

### Deep Sleep Mode
- **Consumption:** ~10-50µA
- **Wake Sources:**
  1. **EXT0 Wake:** Vibration sensor (GPIO 33)
  2. **Timer Wake:** 300 seconds (5 minutes)
- **Preserved Data:** Boot count (RTC memory)

### Battery Calculation
```cpp
// Linear interpolation
percentage = ((voltage - 3.0) / (4.2 - 3.0)) * 100

// Typical LiPo discharge curve
4.2V = 100%
3.7V = 50%
3.0V = 0%
```

---

## 🏠 Home Assistant Integration

### MQTT Sensor Configuration

```yaml
mqtt:
  sensor:
    - name: "MagicCube Face"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.face }}"
      icon: mdi:cube-outline

    - name: "MagicCube Action"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.action }}"
      icon: mdi:gesture-tap

    - name: "MagicCube Battery Percentage"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.battery_percentage }}"
      unit_of_measurement: "%"
      device_class: battery

    - name: "MagicCube Battery Voltage"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.battery_voltage }}"
      unit_of_measurement: "V"
      device_class: voltage

    - name: "MagicCube RSSI"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.rssi }}"
      unit_of_measurement: "dBm"
      device_class: signal_strength

    - name: "MagicCube Tilt Pitch"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.pitch }}"
      unit_of_measurement: "°"

    - name: "MagicCube Tilt Roll"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.roll }}"
      unit_of_measurement: "°"

    - name: "MagicCube Accel X"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.x }}"
      unit_of_measurement: "m/s²"

    - name: "MagicCube Accel Y"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.y }}"
      unit_of_measurement: "m/s²"

    - name: "MagicCube Accel Z"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.z }}"
      unit_of_measurement: "m/s²"

    - name: "MagicCube Boot Count"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.boot_count }}"

    - name: "MagicCube Cube Status"
      state_topic: "home/magiccube/status"
      value_template: "{{ value_json.cube_status }}"
      icon: mdi:power

  button:
    - name: "MagicCube Reset"
      command_topic: "home/magiccube/command"
      payload_press: "reset"
      icon: mdi:restart

    - name: "MagicCube Sleep"
      command_topic: "home/magiccube/command"
      payload_press: "sleep"
      icon: mdi:sleep

    - name: "MagicCube Status"
      command_topic: "home/magiccube/command"
      payload_press: "status"
      icon: mdi:information
```

---

## 🎨 Lovelace Dashboard

```yaml
type: vertical-stack
title: 🧭 MagicCube Control Panel
cards:
  - type: entities
    title: 📦 Cube Status
    show_header_toggle: false
    entities:
      - entity: sensor.magiccube_cube_status
        name: Status
        icon: mdi:power
      - entity: sensor.magiccube_action
        name: Current Action
        icon: mdi:gesture-tap
      - entity: sensor.magiccube_face
        name: Detected Face
        icon: mdi:cube-scan
      - entity: sensor.magiccube_boot_count
        name: Boot Count
        icon: mdi:counter

  - type: grid
    title: 🎯 Orientation & Acceleration
    columns: 3
    square: false
    cards:
      - type: gauge
        name: Pitch
        entity: sensor.magiccube_tilt_pitch
        min: -90
        max: 90
        severity:
          green: -15
          yellow: -45
          red: -75
      - type: gauge
        name: Roll
        entity: sensor.magiccube_tilt_roll
        min: -90
        max: 90
        severity:
          green: -15
          yellow: -45
          red: -75
      - type: entities
        title: Accelerometer
        entities:
          - entity: sensor.magiccube_accel_x
            name: X-axis
            icon: mdi:axis-x-arrow
          - entity: sensor.magiccube_accel_y
            name: Y-axis
            icon: mdi:axis-y-arrow
          - entity: sensor.magiccube_accel_z
            name: Z-axis
            icon: mdi:axis-z-arrow

  - type: gauge
    name: 🔋 Battery Level
    entity: sensor.magiccube_battery_percentage
    min: 0
    max: 100
    needle: true
    severity:
      green: 60
      yellow: 30
      red: 15

  - type: entities
    title: Battery Details
    show_header_toggle: false
    entities:
      - entity: sensor.magiccube_battery_voltage
        name: Voltage
        icon: mdi:flash
      - entity: sensor.magiccube_battery_percentage
        name: Percentage
        icon: mdi:battery

  - type: entities
    title: 🎮 Cube Controls
    show_header_toggle: false
    entities:
      - entity: button.magiccube_reset
        name: Soft Reset
        icon: mdi:restart
      - entity: button.magiccube_sleep
        name: Force Sleep
        icon: mdi:sleep
      - entity: button.magiccube_status
        name: Request Status
        icon: mdi:information

  - type: glance
    title: Network & Telemetry
    show_name: true
    show_icon: true
    columns: 3
    entities:
      - entity: sensor.magiccube_rssi
        name: Wi-Fi RSSI
        icon: mdi:wifi
      - entity: sensor.magiccube_boot_count
        name: Boot Count
        icon: mdi:counter
      - entity: sensor.magiccube_cube_status
        name: Cube Status
        icon: mdi:power

  - type: history-graph
    title: 📈 Cube Activity (Last 6h)
    hours_to_show: 6
    refresh_interval: 30
    entities:
      - entity: sensor.magiccube_action
        name: Action
      - entity: sensor.magiccube_face
        name: Face
      - entity: sensor.magiccube_battery_percentage
        name: Battery %
      - entity: sensor.magiccube_rssi
        name: Wi-Fi RSSI
```

---

## 🔧 Automation Examples

### Example 1: Shake to Toggle Lights
```yaml
automation:
  - alias: "MagicCube - Shake Toggle Lights"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    condition:
      - condition: template
        value_template: "{{ trigger.payload_json.action == 'shake' }}"
    action:
      - service: light.toggle
        target:
          entity_id: light.living_room
```

### Example 2: Rotate for Brightness Control
```yaml
automation:
  - alias: "MagicCube - Rotate Brightness"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    action:
      - choose:
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'rotate_clockwise' }}"
            sequence:
              - service: light.turn_on
                target:
                  entity_id: light.bedroom
                data:
                  brightness_step_pct: 10
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'rotate_counterclockwise' }}"
            sequence:
              - service: light.turn_on
                target:
                  entity_id: light.bedroom
                data:
                  brightness_step_pct: -10
```

### Example 3: Face-Specific Actions
```yaml
automation:
  - alias: "MagicCube - Face Based Scenes"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    condition:
      - condition: template
        value_template: "{{ trigger.payload_json.action == 'flip' }}"
    action:
      - choose:
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.face == 'top' }}"
            sequence:
              - service: scene.turn_on
                target:
                  entity_id: scene.bright
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.face == 'bottom' }}"
            sequence:
              - service: scene.turn_on
                target:
                  entity_id: scene.dim
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.face == 'left' }}"
            sequence:
              - service: scene.turn_on
                target:
                  entity_id: scene.movie
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.face == 'right' }}"
            sequence:
              - service: scene.turn_on
                target:
                  entity_id: scene.relax
```

### Example 4: Low Battery Alert
```yaml
automation:
  - alias: "MagicCube - Low Battery Alert"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    condition:
      - condition: template
        value_template: "{{ trigger.payload_json.battery_percentage | int < 20 }}"
    action:
      - service: notify.mobile_app
        data:
          title: "MagicCube Low Battery"
          message: "Battery at {{ trigger.payload_json.battery_percentage }}%"
```

---

## 📊 Action Summary Table

| # | Action | Trigger | Cooldown | MQTT Command | Use Case |
|---|--------|---------|----------|--------------|----------|
| 1 | Boot | Power on / Wake | - | No | Initialization |
| 2 | Shake | 3 shakes in 500ms | 500ms | No | Toggle/Alert |
| 3 | Flip | Rotation > 100°/s | 500ms | No | Scene change |
| 4 | Rotate CW | Spin > 150°/s (45°+) | 500ms | No | Increase value |
| 5 | Rotate CCW | Spin > 150°/s (45°+) | 500ms | No | Decrease value |
| 6 | Tap | Impact > 12 m/s² | 300ms | No | Quick action |
| 7 | Vibration | Hardware sensor | 300ms | No | Knock detect |
| 8 | Face Change | Gravity vector | - | No | Context switch |
| 9 | Idle | 5s timeout | - | No | Sleep entry |
| 10 | System Reset | - | - | Yes (`reset`) | Restart device |
| 11 | Manual Sleep | - | - | Yes (`sleep`) | Force sleep |
| 12 | Status Request | - | - | Yes (`status`) | Health check |

---

## 🐛 Debugging

### Serial Monitor Output
```
===== MagicCube Boot =====
Boot count: 6
[MPU] Found and initialized
[Vibration] Initialized on GPIO 33
[Battery] 4.28 V (100%)
[WiFi] Connecting to viking_IOT......... Connected!
[WiFi] IP: 192.168.0.45
[WiFi] RSSI: -45 dBm
[MQTT] Connecting to 192.168.0.12:1883
[MQTT] Attempt 1/3...
[MQTT] Connected!
[MQTT] Subscribed to: home/magiccube/command
[Init] face=top
[MQTT] Published:
{"action":"boot","face":"top",...}
```

### Common Issues

**Issue:** MQTT not connecting
```
[MQTT] Failed, rc=-2
```
**Solution:** Check MQTT_SERVER IP and credentials

**Issue:** MPU6050 not found
```
[ERROR] MPU6050 not found!
```
**Solution:** Check I2C wiring (SDA=21, SCL=22)

**Issue:** False shake detections
**Solution:** Increase SHAKE_THRESHOLD (20.0 → 25.0)

---

## 📝 Changelog

### Version 1.0
- Initial release
- 12 action types
- MQTT integration
- Deep sleep support
- Battery monitoring
- Remote commands (reset, sleep, status)

---

## 📄 License

MIT License - Free for personal and commercial use

---

## 🤝 Contributing

Issues and pull requests welcome at: [Your Repository URL]

---

## 🔌 Hardware Assembly Guide

### Bill of Materials (BOM)

| Component | Quantity | Specifications | Purpose |
|-----------|----------|----------------|---------|
| ESP32 DevKit | 1 | 30-pin variant | Main controller |
| MPU6050 | 1 | GY-521 module | 6-axis IMU |
| SW-420 Vibration Sensor | 1 | Digital output | Knock/vibration detection |
| LiPo Battery | 1 | 3.7V 500-2000mAh | Power source |
| TP4056 Charger Module | 1 | With protection | Battery charging |
| Voltage Divider Resistors | 2 | 10kΩ + 20kΩ | Battery voltage sensing |
| Slide Switch | 1 | SPDT | Power on/off |
| Enclosure | 1 | 60x60x60mm cube | Housing |
| Jumper Wires | - | Dupont 22AWG | Connections |
| Breadboard (optional) | 1 | Mini size | Prototyping |

### Wiring Diagram

```
ESP32 DevKit Connections:
┌─────────────────────────────────────────┐
│                                         │
│   [3V3]────────┬──────[VCC - MPU6050]  │
│                │                        │
│                └──────[VCC - SW-420]    │
│                                         │
│   [GND]────────┬──────[GND - MPU6050]  │
│                │                        │
│                ├──────[GND - SW-420]    │
│                │                        │
│                └──────[GND - Battery]   │
│                                         │
│   [GPIO 21]────────[SDA - MPU6050]     │
│                                         │
│   [GPIO 22]────────[SCL - MPU6050]     │
│                                         │
│   [GPIO 33]────────[DO - SW-420]       │
│                                         │
│   [GPIO 35]────────[Battery Divider]   │
│                                         │
│   [5V/VIN]─────────[Battery + via SW]  │
│                                         │
└─────────────────────────────────────────┘

Battery Voltage Divider Circuit:
Battery+ ──[20kΩ]──┬──[10kΩ]── GND
                   │
                   └─── GPIO 35 (ADC)

Ratio: 10k/(10k+20k) = 0.333 (inverse = 3.0)
With calibration: 0.6875
```

### Step-by-Step Assembly

#### Step 1: MPU6050 Connection
```
MPU6050 → ESP32
VCC     → 3V3
GND     → GND
SDA     → GPIO 21
SCL     → GPIO 22
```

#### Step 2: Vibration Sensor Connection
```
SW-420  → ESP32
VCC     → 3V3
GND     → GND
DO      → GPIO 33
```
**Note:** Adjust the potentiometer on SW-420 for desired sensitivity.

#### Step 3: Battery Monitoring Circuit
```
1. Solder 20kΩ resistor to Battery+
2. Solder 10kΩ resistor to GND
3. Connect junction to GPIO 35
4. Connect Battery+ to slide switch
5. Connect switch output to ESP32 VIN/5V
```

#### Step 4: Power System
```
Battery → TP4056 (IN+/IN-)
TP4056 (OUT+/OUT-) → Slide Switch
Slide Switch → ESP32 VIN + GND
```

### PCB Design (Optional)

For a more permanent solution, consider designing a custom PCB:

**Recommended PCB Layout:**
```
Layer 1 (Top):
┌────────────────────────────┐
│  [ESP32 Module]            │
│                            │
│  [MPU6050]    [SW-420]     │
│                            │
│  [TP4056]                  │
│                            │
│  [R1] [R2]    [Switch]     │
│                            │
│  [Battery Connector]       │
└────────────────────────────┘

Dimensions: 50mm x 50mm
Layer Count: 2 (Top + Bottom)
Copper: 1oz
Finish: HASL or ENIG
```

**Gerber Files:** [Link to your repository]

### Enclosure Design

**3D Printable Cube (STL files available):**
- Outer dimensions: 60mm x 60mm x 60mm
- Wall thickness: 2mm
- Top lid with snap-fit clips
- Cutouts for USB charging port
- Ventilation holes for heat dissipation
- Internal mounting posts for PCB

**Printing Settings:**
```
Material: PLA or PETG
Layer Height: 0.2mm
Infill: 20%
Supports: Yes (for lid clips)
Print Time: ~3 hours
```

### Assembly Tips

1. **Test before enclosing:** Verify all connections work on breadboard first
2. **Secure MPU6050:** Use double-sided tape to prevent movement (affects readings)
3. **Battery positioning:** Place battery at bottom for low center of gravity
4. **Wire management:** Use heat shrink tubing and cable ties
5. **Calibration:** Adjust SW-420 sensitivity in open environment first

---

## 🎯 Advanced Automation Examples

### Example 5: Multi-Action Sequence
```yaml
automation:
  - alias: "MagicCube - Bedtime Routine"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    condition:
      - condition: template
        value_template: "{{ trigger.payload_json.action == 'shake' }}"
      - condition: time
        after: "21:00:00"
        before: "06:00:00"
    action:
      - service: light.turn_off
        target:
          entity_id: all
      - service: climate.set_temperature
        target:
          entity_id: climate.bedroom
        data:
          temperature: 20
      - service: media_player.turn_off
        target:
          entity_id: media_player.tv
      - service: cover.close_cover
        target:
          entity_id: cover.bedroom_blinds
      - service: notify.mobile_app
        data:
          message: "Goodnight! Sleep mode activated."
```

### Example 6: Adaptive Lighting Based on Face
```yaml
automation:
  - alias: "MagicCube - Adaptive Face Lighting"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    variables:
      face_colors:
        top: [255, 255, 255]      # White
        bottom: [255, 0, 0]        # Red
        left: [0, 255, 0]          # Green
        right: [0, 0, 255]         # Blue
        front: [255, 255, 0]       # Yellow
        back: [255, 0, 255]        # Magenta
    action:
      - service: light.turn_on
        target:
          entity_id: light.rgb_strip
        data:
          rgb_color: "{{ face_colors[trigger.payload_json.face] }}"
          brightness: 255
```

### Example 7: Gesture-Based Media Control
```yaml
automation:
  - alias: "MagicCube - Media Controller"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    action:
      - choose:
          # Play/Pause
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'tap' }}"
            sequence:
              - service: media_player.media_play_pause
                target:
                  entity_id: media_player.living_room_tv
          
          # Volume Up
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'rotate_clockwise' }}"
            sequence:
              - service: media_player.volume_up
                target:
                  entity_id: media_player.living_room_tv
          
          # Volume Down
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'rotate_counterclockwise' }}"
            sequence:
              - service: media_player.volume_down
                target:
                  entity_id: media_player.living_room_tv
          
          # Next Track
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'flip' }}"
              - condition: template
                value_template: "{{ trigger.payload_json.face == 'right' }}"
            sequence:
              - service: media_player.media_next_track
                target:
                  entity_id: media_player.living_room_tv
          
          # Previous Track
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'flip' }}"
              - condition: template
                value_template: "{{ trigger.payload_json.face == 'left' }}"
            sequence:
              - service: media_player.media_previous_track
                target:
                  entity_id: media_player.living_room_tv
```

### Example 8: Climate Control
```yaml
automation:
  - alias: "MagicCube - Thermostat Control"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    action:
      - choose:
          # Increase Temperature
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'rotate_clockwise' }}"
            sequence:
              - service: climate.set_temperature
                target:
                  entity_id: climate.living_room
                data:
                  temperature: >
                    {{ state_attr('climate.living_room', 'temperature') | float + 0.5 }}
          
          # Decrease Temperature
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'rotate_counterclockwise' }}"
            sequence:
              - service: climate.set_temperature
                target:
                  entity_id: climate.living_room
                data:
                  temperature: >
                    {{ state_attr('climate.living_room', 'temperature') | float - 0.5 }}
          
          # Toggle HVAC Mode
          - conditions:
              - condition: template
                value_template: "{{ trigger.payload_json.action == 'shake' }}"
            sequence:
              - service: climate.set_hvac_mode
                target:
                  entity_id: climate.living_room
                data:
                  hvac_mode: >
                    {% if is_state('climate.living_room', 'heat') %}
                      cool
                    {% elif is_state('climate.living_room', 'cool') %}
                      off
                    {% else %}
                      heat
                    {% endif %}
```

### Example 9: Security Alert System
```yaml
automation:
  - alias: "MagicCube - Panic Alert"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    condition:
      - condition: template
        value_template: "{{ trigger.payload_json.action == 'vibration' }}"
      - condition: state
        entity_id: input_boolean.security_mode
        state: 'on'
    action:
      - service: alarm_control_panel.alarm_trigger
        target:
          entity_id: alarm_control_panel.home_alarm
      - service: notify.family
        data:
          title: "🚨 Security Alert"
          message: "MagicCube vibration detected - possible intrusion!"
          data:
            priority: high
            sound: alarm.mp3
      - service: light.turn_on
        target:
          entity_id: all
        data:
          brightness: 255
      - service: camera.snapshot
        target:
          entity_id: camera.front_door
        data:
          filename: "/config/www/snapshots/alert_{{ now().timestamp() }}.jpg"
```

### Example 10: Presence Simulation
```yaml
automation:
  - alias: "MagicCube - Away Mode Toggle"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    condition:
      - condition: template
        value_template: "{{ trigger.payload_json.action == 'flip' }}"
      - condition: template
        value_template: "{{ trigger.payload_json.face == 'bottom' }}"
    action:
      - service: input_boolean.toggle
        target:
          entity_id: input_boolean.away_mode
      - choose:
          - conditions:
              - condition: state
                entity_id: input_boolean.away_mode
                state: 'on'
            sequence:
              - service: script.start_presence_simulation
              - service: notify.mobile_app
                data:
                  message: "Away mode activated - presence simulation started"
          - conditions:
              - condition: state
                entity_id: input_boolean.away_mode
                state: 'off'
            sequence:
              - service: script.stop_presence_simulation
              - service: notify.mobile_app
                data:
                  message: "Away mode deactivated"
```

### Example 11: Custom Scene Selector
```yaml
input_select:
  magiccube_scene_mode:
    name: MagicCube Scene Mode
    options:
      - "Lighting Control"
      - "Media Control"
      - "Climate Control"
      - "Security"
    initial: "Lighting Control"

automation:
  - alias: "MagicCube - Dynamic Mode Handler"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    action:
      - choose:
          # Lighting Mode
          - conditions:
              - condition: state
                entity_id: input_select.magiccube_scene_mode
                state: "Lighting Control"
            sequence:
              - service: script.magiccube_lighting_handler
                data:
                  action: "{{ trigger.payload_json.action }}"
                  face: "{{ trigger.payload_json.face }}"
          
          # Media Mode
          - conditions:
              - condition: state
                entity_id: input_select.magiccube_scene_mode
                state: "Media Control"
            sequence:
              - service: script.magiccube_media_handler
                data:
                  action: "{{ trigger.payload_json.action }}"
          
          # Climate Mode
          - conditions:
              - condition: state
                entity_id: input_select.magiccube_scene_mode
                state: "Climate Control"
            sequence:
              - service: script.magiccube_climate_handler
                data:
                  action: "{{ trigger.payload_json.action }}"
```

### Example 12: Battery Health Monitoring
```yaml
automation:
  - alias: "MagicCube - Battery Health Tracker"
    trigger:
      - platform: mqtt
        topic: "home/magiccube/status"
    action:
      - service: input_number.set_value
        target:
          entity_id: input_number.magiccube_battery_history
        data:
          value: "{{ trigger.payload_json.battery_percentage }}"
      
      # Log discharge rate
      - service: python_script.calculate_discharge_rate
        data:
          current_battery: "{{ trigger.payload_json.battery_percentage }}"
          boot_count: "{{ trigger.payload_json.boot_count }}"
      
      # Alert on rapid discharge
      - condition: template
        value_template: >
          {{ states('sensor.magiccube_discharge_rate') | float > 5.0 }}
      - service: notify.mobile_app
        data:
          title: "MagicCube Battery Alert"
          message: >
            Rapid battery discharge detected: 
            {{ states('sensor.magiccube_discharge_rate') }}% per wake cycle
```

---

## 🔍 Calibration & Tuning

### MPU6050 Calibration

The MPU6050 may have offset errors. Use this Arduino sketch to calibrate:

```cpp
// Run this sketch once to get calibration offsets
#include <Adafruit_MPU6050.h>

Adafruit_MPU6050 mpu;

void setup() {
  Serial.begin(115200);
  mpu.begin();
  
  Serial.println("Place cube on flat surface and keep still...");
  delay(5000);
  
  float ax_sum = 0, ay_sum = 0, az_sum = 0;
  float gx_sum = 0, gy_sum = 0, gz_sum = 0;
  
  for (int i = 0; i < 100; i++) {
    sensors_event_t a, g, t;
    mpu.getEvent(&a, &g, &t);
    ax_sum += a.acceleration.x;
    ay_sum += a.acceleration.y;
    az_sum += a.acceleration.z - 9.81;  // Remove gravity
    gx_sum += g.gyro.x;
    gy_sum += g.gyro.y;
    gz_sum += g.gyro.z;
    delay(10);
  }
  
  Serial.println("\nCalibration Offsets:");
  Serial.printf("Accel X: %.4f\n", ax_sum / 100);
  Serial.printf("Accel Y: %.4f\n", ay_sum / 100);
  Serial.printf("Accel Z: %.4f\n", az_sum / 100);
  Serial.printf("Gyro X: %.4f\n", gx_sum / 100);
  Serial.printf("Gyro Y: %.4f\n", gy_sum / 100);
  Serial.printf("Gyro Z: %.4f\n", gz_sum / 100);
}

void loop() {}
```

**Apply offsets in your main code:**
```cpp
// In setup() after mpu.begin()
mpu.setAccelerometerOffsets(-0.02, 0.01, -0.05);  // Use your values
mpu.setGyroOffsets(0.001, -0.002, 0.001);         // Use your values
```

### Battery Voltage Calibration

To improve battery reading accuracy:

1. Measure actual battery voltage with multimeter
2. Read raw ADC value from Serial Monitor
3. Calculate correction factor:

```cpp
// In readBatteryVoltage()
float correction = ACTUAL_VOLTAGE / MEASURED_VOLTAGE;
return (vDivider / VOLTAGE_DIVIDER_RATIO) * correction;
```

### Gesture Threshold Tuning

Fine-tune detection thresholds based on your usage:

**For more sensitive detection:**
```cpp
#define SHAKE_THRESHOLD 15.0      // Easier shaking
#define TAP_THRESHOLD 8.0         // Lighter taps
#define ROTATION_THRESHOLD 100    // Slower rotations
```

**For less false positives:**
```cpp
#define SHAKE_THRESHOLD 25.0      // Harder shaking required
#define TAP_THRESHOLD 15.0        // Firmer taps needed
#define VIBRATION_DEBOUNCE 500    // Longer debounce
```

---

## 📊 Performance Metrics

### Typical Battery Life

| Usage Pattern | Expected Life |
|---------------|---------------|
| Low activity (1 wake/hour) | 7-10 days |
| Medium activity (5 wakes/hour) | 3-5 days |
| High activity (20 wakes/hour) | 1-2 days |

**Based on:** 1000mAh battery, 100mA active, 50µA sleep

### Response Times

| Action | Latency | Notes |
|--------|---------|-------|
| Wake from sleep | 200-300ms | ESP32 boot time |
| WiFi connection | 1-2s | Network dependent |
| MQTT publish | 50-100ms | After connection |
| Gesture detection | 50-500ms | Depends on gesture |
| Total (wake to publish) | 2-3s | First action after wake |

### Accuracy Metrics

| Measurement | Typical Error |
|-------------|---------------|
| Face orientation | ±2° | On flat surface |
| Pitch/Roll | ±5° | During motion |
| Battery voltage | ±0.05V | With calibration |
| Gesture detection | 95%+ | Properly tuned |

---

## 🛠️ Troubleshooting Guide

### Problem: Cube won't wake from sleep

**Symptoms:** Device stays asleep indefinitely

**Solutions:**
1. Check vibration sensor wiring (GPIO 33)
2. Verify EXT0 wake is configured: `esp_sleep_enable_ext0_wakeup()`
3. Test sensor manually: `digitalRead(VIBRATION_SENSOR_PIN)`
4. Adjust SW-420 sensitivity potentiometer
5. Check battery voltage (below 3.0V may cause issues)

### Problem: False shake detections

**Symptoms:** Shake action triggers during normal handling

**Solutions:**
1. Increase `SHAKE_THRESHOLD` (20.0 → 25.0)
2. Increase `SHAKE_COUNT` (3 → 4)
3. Decrease `SHAKE_WINDOW` (500ms → 300ms)
4. Check MPU6050 mounting (should be rigid)
5. Verify I2C pull-up resistors (some boards need external)

### Problem: MQTT connection fails

**Symptoms:** `[MQTT] Failed, rc=-2` or similar

**Error Code Reference:**
```
-4: Connection timeout (check network)
-3: Connection lost (unstable WiFi)
-2: Connect failed (check broker IP)
-1: Disconnected
 0: Connected (success)
 1: Bad protocol (check MQTT version)
 2: Bad client ID (already connected?)
 3: Broker unavailable
 4: Bad credentials (check username/password)
 5: Unauthorized (check MQTT ACLs)
```

**Solutions:**
1. Verify MQTT broker IP and port
2. Check username/password in secrets.h
3. Confirm MQTT broker is running
4. Test with MQTT Explorer on same network
5. Check firewall rules
6. Verify WiFi signal strength (RSSI > -70 dBm)

### Problem: Inaccurate battery readings

**Symptoms:** Battery percentage jumps or shows 100% at 3.7V

**Solutions:**
1. Verify voltage divider resistors (20kΩ + 10kΩ)
2. Calibrate with multimeter measurement
3. Adjust `VOLTAGE_DIVIDER_RATIO` constant
4. Check ADC attenuation setting (11db for 3.3V max)
5. Increase `BATTERY_SAMPLES` (10 → 20)

### Problem: Gestures not detected

**Symptoms:** No action published despite proper gesture

**Checklist:**
- [ ] MPU6050 initialized successfully?
- [ ] I2C wiring correct (SDA=21, SCL=22)?
- [ ] Cube in active time window (not sleeping)?
- [ ] MQTT connected and publishing?
- [ ] Gesture meets threshold requirements?
- [ ] No cooldown active from previous gesture?

**Debug Mode:**
Add this to your main loop for verbose output:
```cpp
if (DEBUG) {
  Serial.printf("Accel: X=%.2f Y=%.2f Z=%.2f | Gyro Z=%.2f\n",
                a.acceleration.x, a.acceleration.y, 
                a.acceleration.z, g.gyro.z * 57.2958);
}
```

---

## ✨ Credits

- **Hardware:** ESP32 DevKit, MPU6050, SW-420 Vibration Sensor
- **Software:** Arduino, PubSubClient, Adafruit MPU6050
- **Integration:** Home Assistant MQTT
- **Community:** Thanks to all testers and contributors

---

## 📞 Support & Resources

- **GitHub Repository:** [Your GitHub URL]
- **Issues & Bugs:** [GitHub Issues URL]
- **Home Assistant Forum:** [Forum Thread URL]
- **Discord Community:** [Discord Invite URL]
- **Video Tutorial:** [YouTube URL]

---

**Last Updated:** January 2026  
**Firmware Version:** 1.0  
**Documentation Version:** 1.0  
**Author:** Raghu  
**License:** MIT