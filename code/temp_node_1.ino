#include <esp_now.h>
#include <WiFi.h>
#include <DHT.h>

#define DHTPIN 4
#define DHTTYPE DHT22

DHT dht(DHTPIN, DHTTYPE);

// ⚠️ Paste your Gateway's MAC here
uint8_t gatewayMAC[] = {0x70, 0x4B, 0xCA, 0x47, 0x00, 0x64};

typedef struct {
  char nodeID[10];
  float temperature;
  float humidity;
  uint32_t counter;
} SensorData;

SensorData myData;
esp_now_peer_info_t peerInfo;

void onSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  Serial.print("Send: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "OK" : "FAIL");
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  Serial.print("Sensor Node MAC: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed!");
    return;
  }

  esp_now_register_send_cb(onSent);

  memcpy(peerInfo.peer_addr, gatewayMAC, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("Failed to add peer!");
    return;
  }

  strcpy(myData.nodeID, "REAL");
  myData.counter = 0;
  Serial.println("Sensor Node Ready!");
}

void loop() {
  delay(3000);

  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    Serial.println("DHT22 read failed!");
    return;
  }

  myData.temperature = t;
  myData.humidity    = h;
  myData.counter++;

  Serial.printf("[SEND] Temp: %.2f C | Hum: %.2f%% | #%d\n", t, h, myData.counter);
  esp_now_send(gatewayMAC, (uint8_t *)&myData, sizeof(myData));
}