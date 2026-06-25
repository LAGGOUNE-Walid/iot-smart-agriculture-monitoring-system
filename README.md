# IoT Smart Agriculture Monitoring System

A wireless sensor network for real-time monitoring of soil moisture, air quality, and visual surveillance of an agricultural environment. Battery-powered sensor nodes communicate via **ESP-NOW**, and an always-on aggregator node forwards all readings to an **MQTT broker** (e.g., a Raspberry Pi running Mosquitto).

---

## System Architecture

```
┌─────────────────┐      ESP-NOW       ┌──────────────────────┐
│  Soil Node      │ ────────────────►  │                      │
│  (ESP8266 #1)   │                    │   Aggregator Node    │   MQTT   ┌─────────────┐
└─────────────────┘                    │   (ESP8266 AP+STA)   │ ───────► │ MQTT Broker │
                                       │                      │          │ (Raspberry  │
┌─────────────────┐      ESP-NOW       │                      │          │    Pi)      │
│  Air Node       │ ────────────────►  │                      │          └─────────────┘
│  (ESP8266 #2)   │                    └──────────────────────┘
└─────────────────┘

┌─────────────────┐      HTTP POST     ┌─────────────────────┐
│  Camera Node    │ ────────────────►  │  Image Server       │
│  (ESP32-CAM)    │                    │  (Raspberry Pi)     │
└─────────────────┘                    └─────────────────────┘
```

---

## Node Descriptions

### 1. Aggregator — `DEEPSLEEP_Agg_final.ino`
**Board:** ESP8266 (NodeMCU / Wemos D1 Mini)

- Runs continuously (no deep sleep)
- Creates a Wi-Fi soft-AP that sensor nodes connect to for ESP-NOW
- Simultaneously connects to the MQTT broker as a Wi-Fi station
- Receives sensor packets from both sensor nodes via ESP-NOW
- Publishes JSON payloads to the MQTT broker
- Buffers payloads in RAM if the broker is temporarily unreachable and flushes on reconnect

**MQTT Topics published:**

| Topic              | Payload fields                                              |
|--------------------|-------------------------------------------------------------|
| `sensors/soil`     | `node_id`, `soil1`–`soil5` (moisture %)                    |
| `sensors/air`      | `node_id`, `temperature` (°C), `humidity` (%), `pressure` (hPa) |
| `sensors/battery`  | `node_id`, `batteryLevel` (%), `voltage` (V)               |

---

### 2. Soil Moisture Node — `DEEPSLEEP_Moist_final.ino`
**Board:** ESP8266 (NodeMCU / Wemos D1 Mini)

- Reads **5 capacitive soil moisture sensors** through a CD4051 8-channel analog multiplexer
- Reads battery voltage from a dedicated multiplexer channel (voltage divider R1=R2)
- Applies an **auto-irrigation** decision: if the driest sensor reads below 90% moisture, the relay is activated for 30 seconds to run a water pump
- Sends all data to the aggregator via ESP-NOW
- Deep sleeps for **1 hour** between measurements

**Pin wiring:**

| Signal        | ESP8266 Pin |
|---------------|-------------|
| MUX S0        | D7          |
| MUX S1        | D6          |
| MUX S2        | D5          |
| MUX output    | A0          |
| Relay (pump)  | D4          |

> The relay is **active-low** (LOW = pump ON, HIGH = pump OFF).

---

### 3. Air Quality Node — `DEEPSLEEP_node_2_bme.ino`
**Board:** ESP8266 (NodeMCU / Wemos D1 Mini)

- Reads **temperature, humidity, and barometric pressure** from a BME280 over I2C (address `0x76`)
- Reads battery voltage from the ADC (voltage divider R1=R2)
- Sends data to the aggregator via ESP-NOW
- Waits 30 seconds before sleeping to synchronise wakeup timing with the soil node
- Deep sleeps for **1 hour** between measurements

**Calibration offsets** (applied in firmware, adjust as needed):
- Temperature: −0.5 °C
- Humidity: +10 %

---

### 4. Camera Node — `ESP32CAM_RPI.ino`
**Board:** AI Thinker ESP32-CAM

- Connects to the Wi-Fi network and captures a JPEG image every **10 seconds**
- Sends each image as an HTTP POST (`image/jpeg`) to the image server
- A PIR sensor is wired to GPIO 13 (configurable for motion-triggered capture)

**Server endpoint:** `POST http://<server_ip>:8080/api/image`

---

## Hardware Requirements

| Component                         | Qty | Used by              |
|-----------------------------------|-----|----------------------|
| ESP8266 (NodeMCU or D1 Mini)      | 3   | Aggregator, Soil, Air |
| AI Thinker ESP32-CAM              | 1   | Camera node          |
| BME280 sensor (I2C)               | 1   | Air node             |
| Capacitive soil moisture sensors  | 5   | Soil node            |
| CD4051 analog multiplexer         | 1   | Soil node            |
| LiPo battery (3.7V)               | 2   | Soil & Air nodes     |
| Relay module (active-low, 5V)     | 1   | Soil node            |
| Water pump                        | 1   | Soil node            |
| PIR motion sensor                 | 1   | Camera node          |
| Raspberry Pi (or equivalent)      | 1   | MQTT broker + image server |

---

## Software Dependencies

Install these libraries via the **Arduino Library Manager**:

- `PubSubClient` — MQTT client
- `Adafruit BME280 Library`
- `Adafruit Unified Sensor`

Board packages required (Arduino Boards Manager):
- **ESP8266** by ESP8266 Community
- **ESP32** by Espressif Systems

---

## Configuration

All credentials and addresses are defined as constants at the top of each sketch. Update these before flashing:

```cpp
const char* ssid          = "YOUR_WIFI_SSID";
const char* password      = "YOUR_WIFI_PASSWORD";
const char* mqtt_server   = "192.168.x.x";   // MQTT broker IP
const char* serverUrl     = "http://192.168.x.x:8080/api/image"; // Camera node only
```

MAC addresses of the aggregator (needed by the sensor nodes) can be found by running the aggregator with `Serial.println(WiFi.macAddress())` in `setup()`.

---

## MQTT Broker Setup (Mosquitto on Raspberry Pi)

```bash
sudo apt update && sudo apt install mosquitto mosquitto-clients -y
sudo systemctl enable mosquitto
```

Create `/etc/mosquitto/conf.d/default.conf`:
```
listener 1883
allow_anonymous false
password_file /etc/mosquitto/passwd
```

Add credentials:
```bash
sudo mosquitto_passwd -c /etc/mosquitto/passwd admin
sudo systemctl restart mosquitto
```

Monitor live data:
```bash
mosquitto_sub -h localhost -u admin -P admin -t "sensors/#" -v
```

---

## Deep Sleep Synchronisation

Both sensor nodes wake up, take readings (~5–10 s), transmit via ESP-NOW, optionally run the pump, and sleep for exactly 1 hour. The air node adds a 30-second delay before sleeping so that both nodes complete their work in roughly the same window and don't collide on the ESP-NOW channel.

The aggregator stays on at all times and is powered from mains. Sensor nodes are battery-powered with expected runtime of several weeks depending on capacity and irrigation frequency.
