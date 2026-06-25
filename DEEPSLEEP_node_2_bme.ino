#include <ESP8266WiFi.h>
#include <espnow.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

#define BOARD_ID 2

// Aggregator receiver MAC address
uint8_t receiverMAC[] = {0xAC, 0x0B, 0xFB, 0xD7, 0xCB, 0xC0};

typedef struct {
  int   id;
  float temperature;
  float humidity;
  float pressure;
  float voltage;
  int   bat_percentage;
} AirData;

AirData         airData;
Adafruit_BME280 bme;
int             sensorValue;
const float     calibration = 0.04f; // ADC offset correction

float mapfloat(float x, float in_min, float in_max, float out_min, float out_max) {
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

float readBatteryVoltage() {
  // Voltage divider R1=R2, so multiply raw voltage by 2
  sensorValue      = analogRead(A0);
  float voltage    = ((sensorValue * 3.3f) / 1024.0f) * 2.0f - calibration;
  int   batPercent = (int)mapfloat(voltage, 2.8f, 4.1f, 0, 100);
  airData.bat_percentage = constrain(batPercent, 1, 100);
  return voltage;
}

void readBatteryData() {
  airData.voltage        = readBatteryVoltage();
  airData.bat_percentage = (int)mapfloat(airData.voltage, 2.8f, 4.1f, 0, 100);
  airData.bat_percentage = constrain(airData.bat_percentage, 1, 100);
  Serial.print("Battery: "); Serial.print(airData.voltage); Serial.print("V  ");
  Serial.print(airData.bat_percentage); Serial.println("%");
}

void setup() {
  Serial.begin(115200);
  Serial.println("Air node starting...");

  WiFi.mode(WIFI_STA);

  if (esp_now_init() != 0) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);
  esp_now_add_peer(receiverMAC, ESP_NOW_ROLE_SLAVE, 1, NULL, 0);

  if (!bme.begin(0x76)) {
    Serial.println("BME280 not found — check wiring");
    while (1);
  }

  airData.id          = BOARD_ID;
  // Sensor-specific calibration offsets determined empirically
  airData.temperature = bme.readTemperature() - 0.5f;
  airData.humidity    = bme.readHumidity()    + 10.0f;
  airData.pressure    = bme.readPressure()    / 100.0f; // Pa → hPa
  readBatteryData();

  esp_now_send(receiverMAC, (uint8_t*)&airData, sizeof(airData));
  Serial.println("Air data sent via ESP-NOW");

  Serial.print("Temperature: "); Serial.print(airData.temperature); Serial.println(" °C");
  Serial.print("Humidity:    "); Serial.print(airData.humidity);    Serial.println(" %");
  Serial.print("Pressure:    "); Serial.print(airData.pressure);    Serial.println(" hPa");
  Serial.print("Battery:     "); Serial.print(airData.bat_percentage); Serial.println("%");

  // Delay synchronises wakeup with the soil node so both sleep for the same hour.
  // The soil node takes ~35s for sensor reads + possible pump run before sleeping.
  delay(30000);
  Serial.println("Going to sleep for 1 hour");
  ESP.deepSleep(3600e6);
}

void loop() {
  // Deep sleep: execution resumes from setup() on each wakeup
}
