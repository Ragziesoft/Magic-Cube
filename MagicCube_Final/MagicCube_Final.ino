/*
  MagicCube - ESP32 DevKit (complete, corrected)
  - MPU6050 telemetry (pitch/roll)
  - Battery reading (ADC)
  - MQTT publish (JSON)
  - Vibration sensor on GPIO33 (interrupt + EXT0 wake)
  - Deep sleep timer fallback
*/

#include <Arduino.h>
#include "secrets.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include <esp_task_wdt.h>

// Non-secret device config - kept out of secrets.h on purpose.
#define MQTT_CLIENT_ID      "MagicCube"
#define MQTT_PUBLISH_TOPIC  "home/magiccube/status"
#define MQTT_SUBSCRIBE_TOPIC "home/magiccube/command"

#define DEBUG true
#define ACTIVE_TIME 5000
#define SAMPLE_INTERVAL 50
#define WDT_TIMEOUT 30
#define SLEEP_DURATION 300

#define VIBRATION_SENSOR_PIN 33
#define I2C_SDA 21
#define I2C_SCL 22
#define BATTERY_PIN 35

#define VOLTAGE_DIVIDER_RATIO 0.6875
#define ADC_MAX_VALUE 4095.0
#define ADC_REFERENCE_VOLTAGE 3.3
#define BATTERY_SAMPLES 10
#define BATTERY_MIN_VOLTAGE 3.0
#define BATTERY_CRITICAL_VOLTAGE 2.8

#define SHAKE_THRESHOLD 20.0
#define SHAKE_COUNT 3
#define SHAKE_WINDOW 500
#define ROTATION_THRESHOLD 150
#define ROTATION_MIN_ANGLE 45
#define FLIP_THRESHOLD 100
#define TAP_THRESHOLD 12.0
#define TAP_DURATION 100

#define WIFI_RETRY_COUNT 20
#define WIFI_RETRY_DELAY 500
#define MQTT_RETRY_COUNT 3
#define MQTT_RETRY_DELAY 1000

#define MPU_INIT_RETRIES 3
#define MPU_READ_RETRIES 5
#define MPU_STABILITY_DELAY 200

#define VIBRATION_DEBOUNCE 200

WiFiClient espClient;
PubSubClient client(espClient);
Adafruit_MPU6050 mpu;

RTC_DATA_ATTR int bootCount = 0;
int consecutiveErrors = 0;
int mpuFailCount = 0;
bool mpuReady = false;

volatile bool vibrationDetected = false;
unsigned long lastVibrationTime = 0;
unsigned long wakeTime = 0;
float batteryVoltage = 0.0;
int batteryPercentage = 0;

String currentFace = "unknown";
String lastFace = "unknown";
unsigned long lastActionTime = 0;

int shakeCount = 0;
unsigned long firstShakeTime = 0;
unsigned long lastShakeTime = 0;

float totalRotation = 0.0;
bool isRotating = false;

// ---------------------------------------------------

void connectWiFi();
void connectMQTT();
bool initMPU();
bool readMPU(sensors_event_t &a, sensors_event_t &g, sensors_event_t &temp);
float readBatteryVoltage();
int calculateBatteryPercentage(float voltage);
void sendToHass(String action, String face, sensors_event_t a);
void goToSleep();
String detectOrientation(sensors_event_t a);
bool detectShake(sensors_event_t a);
bool detectRotation(sensors_event_t g);
bool detectFlip(sensors_event_t a, sensors_event_t g);
bool detectTap(sensors_event_t a);
void setupVibrationSensor();
bool checkVibration();
void IRAM_ATTR vibrationISR();

// ---------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(200);

  // Arduino-ESP32 core 3.x/IDF5 watchdog API (config-struct form).
  esp_task_wdt_config_t wdtConfig = {
    .timeout_ms = WDT_TIMEOUT * 1000,
    .idle_core_mask = 0,
    .trigger_panic = true
  };
  esp_task_wdt_init(&wdtConfig);
  esp_task_wdt_add(NULL);

  bootCount++;
  if (DEBUG) {
    Serial.println("\n===== MagicCube Boot =====");
    Serial.printf("Boot count: %d\n", bootCount);
  }

  esp_sleep_wakeup_cause_t wakeupCause = esp_sleep_get_wakeup_cause();
  bool routineTimerWake = (wakeupCause == ESP_SLEEP_WAKEUP_TIMER);
  if (DEBUG) Serial.printf("[Boot] wakeup_cause=%d\n", (int)wakeupCause);

  Wire.begin(I2C_SDA, I2C_SCL);
  mpuReady = initMPU();

  analogReadResolution(12);
  analogSetPinAttenuation(BATTERY_PIN, ADC_11db);
  setupVibrationSensor();

  batteryVoltage = readBatteryVoltage();
  batteryPercentage = calculateBatteryPercentage(batteryVoltage);
  if (DEBUG) Serial.printf("[Battery] %.2f V (%d%%)\n", batteryVoltage, batteryPercentage);

  if (batteryVoltage <= BATTERY_CRITICAL_VOLTAGE) {
    if (DEBUG) Serial.println("[Battery] CRITICAL - skipping WiFi/MQTT, sleeping immediately");
    goToSleep();
    return; // unreachable, esp_deep_sleep_start() does not return
  }

  connectWiFi();
  bool wifiOk = (WiFi.status() == WL_CONNECTED);
  if (wifiOk) {
    connectMQTT();
  } else if (DEBUG) {
    Serial.println("[MQTT] Skipping - WiFi not connected");
  }

  sensors_event_t a = {}, g = {}, temp = {};
  if (mpuReady) readMPU(a, g, temp);
  currentFace = detectOrientation(a);
  lastFace = currentFace;
  if (DEBUG) Serial.printf("[Init] face=%s\n", currentFace.c_str());
  sendToHass("boot", currentFace, a);
  wakeTime = millis();

  // On a routine timer-fallback wake (no vibration trigger) skip the full
  // active gesture-sensing window to save power - just report a heartbeat.
  if (!routineTimerWake) {
    while (millis() - wakeTime < ACTIVE_TIME) {
      esp_task_wdt_reset();

      if (!readMPU(a, g, temp)) {
        delay(SAMPLE_INTERVAL);
        continue;
      }

      if (checkVibration()) {
        sendToHass("vibration", currentFace, a);
        lastActionTime = millis();
        delay(300);
      }
      else if (detectShake(a)) {
        sendToHass("shake", currentFace, a);
        lastActionTime = millis();
        delay(500);
      }
      else if (detectFlip(a, g)) {
        delay(300);
        String newFace = currentFace;
        sensors_event_t na, ng, nt;
        if (readMPU(na, ng, nt)) {
          a = na;
          newFace = detectOrientation(a);
        }
        sendToHass("flip", newFace, a);
        lastFace = currentFace;
        currentFace = newFace;
        lastActionTime = millis();
        delay(500);
      }
      else if (detectRotation(g)) {
        sendToHass(
          totalRotation > 0 ? "rotate_clockwise" : "rotate_counterclockwise",
          currentFace, a
        );
        lastActionTime = millis();
        delay(500);
      }
      else if (detectTap(a)) {
        sendToHass("tap", currentFace, a);
        lastActionTime = millis();
        delay(300);
      }

      delay(SAMPLE_INTERVAL);
    }
  }

  sensors_event_t a2 = a, g2 = g, t2 = temp;
  String finalFace = currentFace;
  if (mpuReady && readMPU(a2, g2, t2)) {
    finalFace = detectOrientation(a2);
  }
  sendToHass(routineTimerWake ? "heartbeat" : "idle", finalFace, a2);

  goToSleep();
}

void loop() {}

// ---------------- Vibration sensor ----------------

void setupVibrationSensor() {
  pinMode(VIBRATION_SENSOR_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(VIBRATION_SENSOR_PIN), vibrationISR, RISING);
  if (DEBUG) Serial.printf("[Vibration] Initialized on GPIO %d\n", VIBRATION_SENSOR_PIN);
}

void IRAM_ATTR vibrationISR() {
  vibrationDetected = true;
}

bool checkVibration() {
  if (vibrationDetected) {
    unsigned long now = millis();
    if (now - lastVibrationTime > VIBRATION_DEBOUNCE) {
      lastVibrationTime = now;
      vibrationDetected = false;
      if (digitalRead(VIBRATION_SENSOR_PIN) == HIGH) {
        if (DEBUG) Serial.println("[Vibration] Confirmed");
        return true;
      }
    } else {
      vibrationDetected = false;
    }
  }
  return false;
}

// ---------------- MPU6050 ----------------

bool initMPU() {
  for (int i = 0; i < MPU_INIT_RETRIES; i++) {
    if (mpu.begin()) {
      mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
      mpu.setGyroRange(MPU6050_RANGE_500_DEG);
      mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
      if (DEBUG) Serial.println("[MPU] Found and initialized");
      return true;
    }
    mpuFailCount++;
    if (DEBUG) Serial.printf("[MPU] Init attempt %d/%d failed\n", i + 1, MPU_INIT_RETRIES);
    delay(MPU_STABILITY_DELAY);
  }
  Serial.println("[ERROR] MPU6050 not found after retries!");
  return false;
}

bool readMPU(sensors_event_t &a, sensors_event_t &g, sensors_event_t &temp) {
  if (!mpuReady) return false;
  for (int i = 0; i < MPU_READ_RETRIES; i++) {
    if (mpu.getEvent(&a, &g, &temp)) return true;
    delay(10);
  }
  if (DEBUG) Serial.println("[MPU] Read failed after retries");
  return false;
}

// ---------------- WiFi & MQTT ----------------

void connectWiFi() {
  WiFi.mode(WIFI_STA);

  // Static IP skips DHCP negotiation entirely, so every wake-from-deep-sleep
  // reconnect is faster (and doesn't depend on the router handing back the
  // same lease). Values come from secrets.h - keep STATIC_IP_ADDR outside
  // your router's DHCP pool range to avoid address conflicts.
  IPAddress staticIP(STATIC_IP_ADDR);
  IPAddress gateway(STATIC_GATEWAY);
  IPAddress subnet(STATIC_SUBNET);
  IPAddress dns(STATIC_DNS);
  if (!WiFi.config(staticIP, gateway, subnet, dns)) {
    if (DEBUG) Serial.println("[WiFi] Static IP config failed, falling back to DHCP");
  }

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  if (DEBUG) {
    Serial.printf("[WiFi] Connecting to %s", WIFI_SSID);
  }

  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < WIFI_RETRY_COUNT) {
    delay(WIFI_RETRY_DELAY);
    if (DEBUG) Serial.print(".");
    tries++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    if (DEBUG) {
      Serial.println(" Connected!");
      Serial.printf("[WiFi] IP: %s\n", WiFi.localIP().toString().c_str());
      Serial.printf("[WiFi] MAC: %s\n", WiFi.macAddress().c_str());
      Serial.printf("[WiFi] RSSI: %d dBm\n", WiFi.RSSI());
    }
  } else {
    if (DEBUG) {
      Serial.println(" Failed!");
    }
  }
}

void connectMQTT() {
  client.setServer(MQTT_SERVER, MQTT_PORT);

  if (DEBUG) {
    Serial.printf("[MQTT] Connecting to %s:%d\n", MQTT_SERVER, MQTT_PORT);
  }

  int attempts = 0;
  while (!client.connected() && attempts < MQTT_RETRY_COUNT) {
    if (DEBUG) Serial.printf("[MQTT] Attempt %d/%d...\n", attempts + 1, MQTT_RETRY_COUNT);

    // Connect with username and password
    if (client.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASS)) {
      if (DEBUG) Serial.println("[MQTT] Connected!");
      break;
    }

    if (DEBUG) {
      Serial.print("[MQTT] Failed, rc=");
      Serial.println(client.state());
      // Error codes:
      // -4: MQTT_CONNECTION_TIMEOUT
      // -3: MQTT_CONNECTION_LOST
      // -2: MQTT_CONNECT_FAILED
      // -1: MQTT_DISCONNECTED
      //  0: MQTT_CONNECTED
      //  1: MQTT_CONNECT_BAD_PROTOCOL
      //  2: MQTT_CONNECT_BAD_CLIENT_ID
      //  3: MQTT_CONNECT_UNAVAILABLE
      //  4: MQTT_CONNECT_BAD_CREDENTIALS
      //  5: MQTT_CONNECT_UNAUTHORIZED
    }

    delay(MQTT_RETRY_DELAY);
    attempts++;
  }

  if (!client.connected() && DEBUG) {
    Serial.println("[MQTT] Failed to connect after all attempts");
  }
}

// ---------------- Battery ----------------

float readBatteryVoltage() {
  float sum = 0;
  for (int i = 0; i < BATTERY_SAMPLES; i++) {
    sum += analogRead(BATTERY_PIN);
    delay(10);
  }
  float avg = sum / BATTERY_SAMPLES;
  float vDivider = (avg / ADC_MAX_VALUE) * ADC_REFERENCE_VOLTAGE;
  return vDivider / VOLTAGE_DIVIDER_RATIO;
}

int calculateBatteryPercentage(float voltage) {
  const float vMin = 3.0, vMax = 4.2;
  if (voltage <= vMin) return 0;
  if (voltage >= vMax) return 100;
  return (int)(((voltage - vMin) / (vMax - vMin)) * 100.0);
}

// ---------------- Orientation & Gestures ----------------

String detectOrientation(sensors_event_t a) {
  float x = a.acceleration.x;
  float y = a.acceleration.y;
  float z = a.acceleration.z;
  const float FACE_THRESHOLD = 7.0;
  float absX = fabs(x), absY = fabs(y), absZ = fabs(z);
  float maxVal = max(absX, max(absY, absZ));
  if (maxVal < FACE_THRESHOLD) return "unknown";
  if (absZ == maxVal) return (z > 0) ? "top" : "bottom";
  if (absY == maxVal) return (y > 0) ? "right" : "left";
  if (absX == maxVal) return (x > 0) ? "front" : "back";
  return "unknown";
}

bool detectShake(sensors_event_t a) {
  float accelMag = sqrt(
    a.acceleration.x * a.acceleration.x +
    a.acceleration.y * a.acceleration.y +
    a.acceleration.z * a.acceleration.z
  );
  float netAccel = fabs(accelMag - 9.81);
  unsigned long now = millis();

  if (netAccel > SHAKE_THRESHOLD) {
    if (shakeCount == 0) firstShakeTime = now;
    shakeCount++;
    lastShakeTime = now;
    if (shakeCount >= SHAKE_COUNT && (now - firstShakeTime) <= SHAKE_WINDOW) {
      shakeCount = 0;
      return true;
    }
  }
  if (now - firstShakeTime > SHAKE_WINDOW) shakeCount = 0;
  return false;
}

bool detectRotation(sensors_event_t g) {
  float gz = g.gyro.z * 57.2958;
  if (fabs(gz) > ROTATION_THRESHOLD) {
    totalRotation += gz * (SAMPLE_INTERVAL / 1000.0);
    isRotating = true;
  } else if (isRotating) {
    isRotating = false;
    if (fabs(totalRotation) > ROTATION_MIN_ANGLE) {
      totalRotation = 0;
      return true;
    }
  }
  return false;
}

bool detectFlip(sensors_event_t a, sensors_event_t g) {
  // Flip = tilting the cube over (X/Y gyro axes), as distinct from
  // detectRotation()'s in-plane spin, which is measured on the Z axis.
  float gx = g.gyro.x * RAD_TO_DEG;
  float gy = g.gyro.y * RAD_TO_DEG;
  float tiltRate = sqrt(gx * gx + gy * gy);
  return tiltRate > FLIP_THRESHOLD;
}

bool detectTap(sensors_event_t a) {
  static float lastAccelMag = 9.81;
  float accelMag = sqrt(
    a.acceleration.x * a.acceleration.x +
    a.acceleration.y * a.acceleration.y +
    a.acceleration.z * a.acceleration.z
  );
  float change = fabs(accelMag - lastAccelMag);
  lastAccelMag = accelMag;
  return change > TAP_THRESHOLD;
}

// ---------------- MQTT Payload ----------------

void sendToHass(String action, String face, sensors_event_t a) {
  batteryVoltage = readBatteryVoltage();
  batteryPercentage = calculateBatteryPercentage(batteryVoltage);

  float pitch = atan2(-a.acceleration.x,
                      sqrt(a.acceleration.y * a.acceleration.y +
                           a.acceleration.z * a.acceleration.z)) * RAD_TO_DEG;
  float roll = atan2(a.acceleration.y, a.acceleration.z) * RAD_TO_DEG;

  // Get Wi-Fi RSSI
  int rssi = WiFi.RSSI();

  // Determine cube status
  String cubeStatus = (action == "idle") ? "idle" : "active";

  String payload = "{";
  payload += "\"action\":\"" + action + "\",";
  payload += "\"face\":\"" + face + "\",";
  payload += "\"battery_voltage\":" + String(batteryVoltage, 2) + ",";
  payload += "\"battery_percentage\":" + String(batteryPercentage) + ",";
  payload += "\"pitch\":" + String(pitch, 2) + ",";
  payload += "\"roll\":" + String(roll, 2) + ",";
  payload += "\"x\":" + String(a.acceleration.x, 2) + ",";
  payload += "\"y\":" + String(a.acceleration.y, 2) + ",";
  payload += "\"z\":" + String(a.acceleration.z, 2) + ",";
  payload += "\"rssi\":" + String(rssi) + ",";
  payload += "\"boot_count\":" + String(bootCount) + ",";
  payload += "\"cube_status\":\"" + cubeStatus + "\"";
  payload += "}";

  if (client.connected()) {
    client.publish(MQTT_PUBLISH_TOPIC, payload.c_str());
    if (DEBUG) {
      Serial.println("[MQTT] Published:");
      Serial.println(payload);
    }
  } else {
    if (DEBUG) Serial.println("[MQTT] Not connected, skipping publish");
  }
}
// ---------------- Sleep ----------------

void goToSleep() {
  esp_sleep_enable_ext0_wakeup((gpio_num_t)VIBRATION_SENSOR_PIN, 1);
  esp_sleep_enable_timer_wakeup((uint64_t)SLEEP_DURATION * 1000000ULL);
  esp_deep_sleep_start();
}
