#include <ESP8266WiFi.h>
#include <espnow.h>

// Multiplexer (CD4051) control pins
#define MUX_S2 D5
#define MUX_S1 D6
#define MUX_S0 D7

#define BOARD_ID  1
#define RELAY_PIN D4  // Active-low relay: LOW = pump ON, HIGH = pump OFF

// Aggregator receiver MAC addresses
uint8_t receiverMAC1[] = {0xAC, 0x0B, 0xFB, 0xD7, 0xCB, 0xC0};
uint8_t receiverMAC2[] = {0xC4, 0x5B, 0xBE, 0x4A, 0x02, 0xF5};

typedef struct {
  int   id;
  float soil1, soil2, soil3, soil4, soil5;
  float voltage;
  int   bat_percentage;
} SoilData;

SoilData    soilData;
int         sensorValue;
const float calibration = 0.04f; // ADC offset correction

float mapfloat(float x, float in_min, float in_max, float out_min, float out_max) {
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

float readSoilSensor(int s2, int s1, int s0, int maxVal, int minVal) {
  digitalWrite(MUX_S2, s2);
  digitalWrite(MUX_S1, s1);
  digitalWrite(MUX_S0, s0);
  delay(10);
  float raw     = analogRead(A0);
  float percent = map((long)raw, maxVal, minVal, 0, 100);
  Serial.print("Raw ADC: "); Serial.print(raw);
  Serial.print("  Moisture: "); Serial.print(percent); Serial.println("%");
  return percent;
}

float readBatteryVoltage() {
  // MUX channel 7 (HIGH, HIGH, HIGH) is wired to the battery sense line
  // Voltage divider R1=R2, so multiply raw voltage by 2
  digitalWrite(MUX_S2, HIGH);
  digitalWrite(MUX_S1, HIGH);
  digitalWrite(MUX_S0, HIGH);
  delay(10);
  sensorValue       = analogRead(A0);
  float voltage     = ((sensorValue * 3.3f) / 1024.0f) * 2.0f - calibration;
  int   batPercent  = (int)mapfloat(voltage, 2.8f, 4.1f, 0, 100);
  soilData.bat_percentage = constrain(batPercent, 1, 100);
  return voltage;
}

void sendBatteryData() {
  soilData.voltage        = readBatteryVoltage();
  soilData.bat_percentage = (int)mapfloat(soilData.voltage, 2.8f, 4.1f, 0, 100);
  soilData.bat_percentage = constrain(soilData.bat_percentage, 1, 100);
  Serial.print("Battery: "); Serial.print(soilData.voltage); Serial.print("V  ");
  Serial.print(soilData.bat_percentage); Serial.println("%");
}

void sendSoilData() {
  // All channels currently read from MUX Y4 (HIGH, LOW, HIGH) — update per final wiring
  soilData.soil1 = readSoilSensor(HIGH, LOW, HIGH, 686, 279);
  soilData.soil2 = readSoilSensor(HIGH, LOW, HIGH, 686, 279);
  soilData.soil3 = readSoilSensor(HIGH, LOW, HIGH, 686, 279);
  soilData.soil4 = readSoilSensor(HIGH, LOW, HIGH, 686, 279);
  soilData.soil5 = readSoilSensor(HIGH, LOW, HIGH, 686, 279);
}

// Returns true if any sensor is below the dry threshold
bool checkIrrigation() {
  float avg    = (soilData.soil1 + soilData.soil2 + soilData.soil3 +
                  soilData.soil4 + soilData.soil5) / 5.0f;
  float minVal = min(soilData.soil1,
                 min(soilData.soil2,
                 min(soilData.soil3,
                 min(soilData.soil4, soilData.soil5))));

  Serial.print("Avg moisture: "); Serial.println(avg);
  Serial.print("Min moisture: "); Serial.println(minVal);

  if (minVal < 90) {
    Serial.println("Dry threshold crossed — pump needed");
    return true;
  }
  Serial.println("Moisture OK — no irrigation needed");
  return false;
}

void setup() {
  Serial.begin(115200);
  Serial.println("Soil node starting...");

  pinMode(MUX_S2,    OUTPUT);
  pinMode(MUX_S1,    OUTPUT);
  pinMode(MUX_S0,    OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH); // Ensure pump is OFF at boot

  WiFi.mode(WIFI_STA);

  if (esp_now_init() != 0) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);
  esp_now_add_peer(receiverMAC1, ESP_NOW_ROLE_SLAVE, 1, NULL, 0);
  esp_now_add_peer(receiverMAC2, ESP_NOW_ROLE_SLAVE, 1, NULL, 0);

  soilData.id = BOARD_ID;
  sendSoilData();
  sendBatteryData();

  esp_now_send(receiverMAC1, (uint8_t*)&soilData, sizeof(soilData));
  esp_now_send(receiverMAC2, (uint8_t*)&soilData, sizeof(soilData));
  Serial.println("Data sent via ESP-NOW");

  if (checkIrrigation()) {
    digitalWrite(RELAY_PIN, LOW);  // Pump ON
    Serial.println("Pump ON — running for 30s");
    delay(30000);
    digitalWrite(RELAY_PIN, HIGH); // Pump OFF
    Serial.println("Pump OFF");
    delay(5000);
  }

  Serial.println("Going to sleep for 1 hour");
  delay(100);
  ESP.deepSleep(3600e6);
}

void loop() {
  // Deep sleep: execution resumes from setup() on each wakeup
}
