#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>


const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";
const char* MQTT_HOST = "broker.hivemq.com";
const int   MQTT_PORT = 1883;

const char* TOPIC     = "upstart/task-3/readings";

const int DHT_PIN    = 15;
const int LED_PIN    = 2;
const int BUTTON_PIN = 4;   
const unsigned long SAMPLE_MS     = 5000;
const unsigned long WIFI_RETRY_MS = 10000;
const unsigned long MQTT_RETRY_MS = 5000;
const unsigned long ACK_WAIT_MS   = 5000;


const int BUFFER_SIZE = 50;
struct Reading {
  unsigned long seq;
  unsigned long uptimeMs;
  float temp;
  float hum;
};
Reading buf[BUFFER_SIZE];
int head = 0;    
int count = 0;   


WiFiClient net;
PubSubClient mqtt(net);
DHT dht(DHT_PIN, DHT22);

unsigned long bootId;           
unsigned long nextSeq = 1;
unsigned long lastSample = 0;
unsigned long lastWifiTry = 0;
unsigned long lastMqttTry = 0;
unsigned long sentAt = 0;
bool waitingAck = false;
bool outage = false;

void popOldest() {
  head = (head + 1) % BUFFER_SIZE;
  count--;
}

void pushReading(float t, float h) {
  if (count == BUFFER_SIZE) {
    Serial.printf("[BUFFER] full, dropping oldest seq=%lu\n", buf[head].seq);
    popOldest();
    waitingAck = false;
  }
  buf[(head + count) % BUFFER_SIZE] = { nextSeq++, millis(), t, h };
  count++;
}


void onMessage(char* topic, byte* payload, unsigned int length) {
  char msg[160];
  unsigned int n = length < sizeof(msg) - 1 ? length : sizeof(msg) - 1;
  memcpy(msg, payload, n);
  msg[n] = '\0';

  unsigned long boot, seq;
  if (sscanf(msg, "{\"boot\":%lu,\"seq\":%lu", &boot, &seq) != 2) return;

  if (boot == bootId && count > 0 && seq == buf[head].seq) {
    popOldest();
    waitingAck = false;
    Serial.printf("[ACK] seq=%lu delivered, %d left\n", seq, count);
  }
}

void sampleSensor() {
  if (millis() - lastSample < SAMPLE_MS) return;
  lastSample = millis();

  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    Serial.println("[SENSOR] read failed");
    return;
  }
  pushReading(t, h);
  Serial.printf("[SENSOR] seq=%lu T=%.1f H=%.1f buffered=%d\n",
                nextSeq - 1, t, h, count);
}

void keepConnected() {
  if (outage) return;

  if (WiFi.status() != WL_CONNECTED) {
    waitingAck = false;
    if (lastWifiTry == 0 || millis() - lastWifiTry >= WIFI_RETRY_MS) {
      lastWifiTry = millis();
      Serial.println("[WIFI] connecting...");
      net.stop();
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
    }
    return;
  }

  if (!mqtt.connected()) {
    waitingAck = false;
    if (lastMqttTry == 0 || millis() - lastMqttTry >= MQTT_RETRY_MS) {
      lastMqttTry = millis();
      String clientId = "esp32-" + String(esp_random(), HEX);
      Serial.println("[MQTT] connecting...");
      if (mqtt.connect(clientId.c_str()) && mqtt.subscribe(TOPIC)) {
        Serial.println("[MQTT] connected");
      } else {
        Serial.printf("[MQTT] failed, state=%d\n", mqtt.state());
        mqtt.disconnect();
      }
    }
  }
}


void sendBuffered() {
  if (outage || !mqtt.connected() || count == 0) return;
  if (waitingAck && millis() - sentAt < ACK_WAIT_MS) return;

  Reading r = buf[head];
  char msg[160];
  snprintf(msg, sizeof(msg),
           "{\"boot\":%lu,\"seq\":%lu,\"uptime_ms\":%lu,\"temp\":%.1f,\"hum\":%.1f}",
           bootId, r.seq, r.uptimeMs, r.temp, r.hum);

  sentAt = millis();
  waitingAck = mqtt.publish(TOPIC, msg);
  Serial.printf("[SEND] seq=%lu %s\n", r.seq, waitingAck ? "published" : "failed");
}

void checkButton() {
  static bool last = HIGH;
  static unsigned long changedAt = 0;

  bool now = digitalRead(BUTTON_PIN);
  if (now == last || millis() - changedAt < 50) return;
  last = now;
  changedAt = millis();
  if (now != LOW) return;

  outage = !outage;
  if (outage) {
    Serial.println("[TEST] network outage ON");
    mqtt.disconnect();
    WiFi.disconnect();
    waitingAck = false;
  } else {
    Serial.println("[TEST] network outage OFF, reconnecting");
  }
}


void updateLed() {
  if (!outage && WiFi.status() == WL_CONNECTED) {
    if (mqtt.connected()) digitalWrite(LED_PIN, HIGH);
    else digitalWrite(LED_PIN, (millis() / 500) % 2);
  } else {
    digitalWrite(LED_PIN, (millis() / 100) % 2);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  dht.begin();

  bootId = esp_random();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);   

  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setSocketTimeout(5);
}

void loop() {
  checkButton();
  keepConnected();
  mqtt.loop();
  sampleSensor();
  sendBuffered();
  updateLed();
  delay(10);
}
