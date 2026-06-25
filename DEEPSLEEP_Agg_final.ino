#include <ESP8266WiFi.h>
#include <espnow.h>
#include <PubSubClient.h>

// Network & MQTT configuration
const char* ssid          = "L.T.I.R";
const char* password      = "123456789";
const char* mqtt_server   = "192.168.1.109";
const int   mqtt_port     = 1883;
const char* mqtt_user     = "admin";
const char* mqtt_password = "admin";

// Static IP for AP mode
IPAddress apIP(192, 168, 1, 1);
IPAddress apMask(255, 255, 255, 0);

WiFiClient   espClient;
PubSubClient client(espClient);

// ESP-NOW sensor node IDs
#define SOIL_SENSOR_ID 1
#define AIR_SENSOR_ID  2

typedef struct {
  int   id;
  float soil1, soil2, soil3, soil4, soil5;
  float voltage;
  int   bat_percentage;
} SoilData;

typedef struct {
  int   id;
  float temperature, humidity, pressure;
  float voltage;
  int   bat_percentage;
} AirData;

SoilData receivedSoilData;
AirData  receivedAirData;

// Buffered payloads for when the MQTT broker is temporarily unreachable
String soilPayload;
String airPayload;
String soilBatPayload;
String airBatPayload;
bool   dataReadyToSend = false;

unsigned long lastSendTime = 0;

void reconnect() {
  if (!client.connected()) {
    if (client.connect("ESP8266_Aggregator", mqtt_user, mqtt_password)) {
      Serial.println("MQTT connected");
      if (dataReadyToSend) {
        Serial.println("Flushing buffered data...");
        client.publish("sensors/soil",    soilPayload.c_str());
        client.publish("sensors/battery", soilBatPayload.c_str());
        dataReadyToSend = false;
      }
    } else {
      Serial.print("MQTT connection failed, rc=");
      Serial.print(client.state());
      Serial.println(" — retrying in 2s");
      delay(2000);
    }
  }
}

void onDataRecv(uint8_t *mac, uint8_t *incomingData, uint8_t len) {
  int receivedID;
  memcpy(&receivedID, incomingData, sizeof(int));

  if (receivedID == SOIL_SENSOR_ID) {
    memcpy(&receivedSoilData, incomingData, sizeof(receivedSoilData));
    Serial.println("Received soil data");

    String payload = "{";
    payload += "\"node_id\":" + String(receivedID) + ",";
    for (int i = 0; i < 5; i++) {
      payload += "\"soil" + String(i + 1) + "\":" + String(((float*)&receivedSoilData.soil1)[i]);
      if (i < 4) payload += ",";
    }
    payload += "}";

    String batPayload = "{";
    batPayload += "\"node_id\":"     + String(receivedID) + ",";
    batPayload += "\"batteryLevel\":" + String(receivedSoilData.bat_percentage) + ",";
    batPayload += "\"voltage\":"     + String(receivedSoilData.voltage);
    batPayload += "}";

    if (!client.connected()) {
      soilPayload     = payload;
      soilBatPayload  = batPayload;
      dataReadyToSend = true;
    } else {
      client.publish("sensors/soil",    payload.c_str());
      client.publish("sensors/battery", batPayload.c_str());
    }

  } else if (receivedID == AIR_SENSOR_ID) {
    memcpy(&receivedAirData, incomingData, sizeof(receivedAirData));
    Serial.println("Received air data");

    String payload = "{";
    payload += "\"node_id\":"     + String(receivedID) + ",";
    payload += "\"temperature\":" + String(receivedAirData.temperature) + ",";
    payload += "\"humidity\":"    + String(receivedAirData.humidity)    + ",";
    payload += "\"pressure\":"    + String(receivedAirData.pressure);
    payload += "}";

    String batPayload = "{";
    batPayload += "\"node_id\":"      + String(receivedID) + ",";
    batPayload += "\"batteryLevel\":" + String(receivedAirData.bat_percentage) + ",";
    batPayload += "\"voltage\":"      + String(receivedAirData.voltage);
    batPayload += "}";

    if (!client.connected()) {
      airPayload      = payload;
      airBatPayload   = batPayload;
      dataReadyToSend = true;
    } else {
      client.publish("sensors/air",    payload.c_str());
      client.publish("sensors/battery", batPayload.c_str());
    }
  }
}

void setup() {
  Serial.begin(115200);

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(apIP, apIP, apMask);
  WiFi.softAP(ssid, password);
  Serial.println("Wi-Fi AP configured");

  if (esp_now_init() != 0) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_set_self_role(ESP_NOW_ROLE_SLAVE);
  esp_now_register_recv_cb(onDataRecv);

  client.setServer(mqtt_server, mqtt_port);
}

void loop() {
  reconnect();
  client.loop();

  if (dataReadyToSend && client.connected()) {
    Serial.println("Sending buffered data...");
    client.publish("sensors/soil",    soilPayload.c_str());
    client.publish("sensors/battery", soilBatPayload.c_str());
    client.publish("sensors/air",     airPayload.c_str());
    client.publish("sensors/battery", airBatPayload.c_str());
    dataReadyToSend = false;
    lastSendTime    = millis();
  }
}
