/*
 * Pertemuan 10 - Kontrol Jarak Jauh (ESP32)
 *
 * - Publish suhu DHT22 setiap 3 detik        -> iot/<NIM>/sensor/suhu
 * - Subscribe perintah relay "ON"/"OFF"      -> iot/<NIM>/aktuator/relay  (GPIO 26)
 * - Subscribe nilai PWM 0-255                -> iot/<NIM>/aktuator/pwm    (GPIO 2)
 * - Publish status nyata sebagai feedback    -> iot/<NIM>/status/relay, iot/<NIM>/status/pwm
 *
 * Library (Library Manager):
 *   - PubSubClient            (Nick O'Leary)
 *   - DHT sensor library      (Adafruit)  + Adafruit Unified Sensor
 * Board: ESP32 Dev Module (ESP32 core 2.x maupun 3.x).
 *
 * Pengkabelan:
 *   DHT22 data  -> GPIO 4  (beri resistor pull-up 10k ke 3V3 jika sensor tanpa modul)
 *   Relay/LED   -> GPIO 26 (LED lewat resistor 220 ohm ke GND)
 *   LED PWM     -> GPIO 2  (LED lewat resistor 220 ohm ke GND; GPIO 2 juga LED bawaan banyak board)
 */
#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

// ================= KONFIGURASI (ubah sesuai jaringanmu) =================
const char* WIFI_SSID = "NAMA_WIFI";
const char* WIFI_PASS = "PASSWORD_WIFI";

// IP komputer yang menjalankan Mosquitto. JANGAN "localhost": bagi ESP32 itu adalah dirinya sendiri.
const char* MQTT_HOST = "192.168.1.10";
const uint16_t MQTT_PORT = 1883;

#define NIM "2210010403"
const char* TOPIC_SUHU         = "iot/" NIM "/sensor/suhu";
const char* TOPIC_RELAY        = "iot/" NIM "/aktuator/relay";
const char* TOPIC_PWM          = "iot/" NIM "/aktuator/pwm";
const char* TOPIC_STATUS_RELAY = "iot/" NIM "/status/relay";
const char* TOPIC_STATUS_PWM   = "iot/" NIM "/status/pwm";

// ================= PIN & PARAMETER =================
const int DHT_PIN = 4;
#define DHT_TYPE DHT22
const int RELAY_PIN = 26;
const bool RELAY_ACTIVE_HIGH = true;   // ubah ke false jika modul relay aktif LOW
const int PWM_PIN = 2;
const int PWM_FREQ = 5000;
const int PWM_RES = 8;                 // 8 bit -> 0..255
const unsigned long INTERVAL_MS = 3000;
const unsigned long MQTT_RETRY_MS = 5000;

// PWM: fungsi LEDC berbeda antara ESP32 core 2.x dan 3.x
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  #define PWM_SETUP()    ledcAttach(PWM_PIN, PWM_FREQ, PWM_RES)
  #define PWM_WRITE(v)   ledcWrite(PWM_PIN, (v))
#else
  #define PWM_CHANNEL    0
  #define PWM_SETUP()    do { ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RES); ledcAttachPin(PWM_PIN, PWM_CHANNEL); } while (0)
  #define PWM_WRITE(v)   ledcWrite(PWM_CHANNEL, (v))
#endif

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
DHT dht(DHT_PIN, DHT_TYPE);

bool relayOn = false;
int pwmValue = 0;
unsigned long lastPublish = 0;
unsigned long lastMqttTry = 0;

// ================= AKTUATOR =================
void applyRelay(bool on) {
  relayOn = on;
  digitalWrite(RELAY_PIN, (on == RELAY_ACTIVE_HIGH) ? HIGH : LOW);
}

void publishStatus() {
  mqtt.publish(TOPIC_STATUS_RELAY, relayOn ? "ON" : "OFF", true);   // retained
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", pwmValue);
  mqtt.publish(TOPIC_STATUS_PWM, buf, true);
}

void handleRelay(const String& msg) {
  if (msg == "ON" || msg == "1") {
    applyRelay(true);
  } else if (msg == "OFF" || msg == "0") {
    applyRelay(false);
  } else {
    Serial.println("[AKTUATOR] Perintah relay tidak dikenal: " + msg);
    return;
  }
  Serial.println(String("[AKTUATOR] Relay ") + (relayOn ? "ON" : "OFF"));
  publishStatus();
}

void handlePwm(const String& msg) {
  char* end = nullptr;
  long v = strtol(msg.c_str(), &end, 10);
  if (msg.length() == 0 || *end != '\0' || v < 0 || v > 255) {
    Serial.println("[AKTUATOR] Nilai PWM tidak valid (harus 0-255): " + msg);
    return;
  }
  pwmValue = (int)v;
  PWM_WRITE(pwmValue);
  Serial.println("[AKTUATOR] PWM = " + String(pwmValue) + "/255");
  publishStatus();
}

// ================= CALLBACK MQTT =================
void onMessage(char* topic, byte* payload, unsigned int length) {
  String msg;
  msg.reserve(length);
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  Serial.println("[MQTT] Pesan masuk [" + String(topic) + "]: " + msg);

  if (strcmp(topic, TOPIC_RELAY) == 0)      handleRelay(msg);
  else if (strcmp(topic, TOPIC_PWM) == 0)   handlePwm(msg);
}

// ================= KONEKSI =================
void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("[WIFI] Menghubungkan");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[WIFI] Terhubung, IP: " + WiFi.localIP().toString());
}

// Non-blocking: dicoba ulang tiap MQTT_RETRY_MS supaya loop() tetap berjalan
void ensureMqtt() {
  if (mqtt.connected()) return;
  unsigned long now = millis();
  if (now - lastMqttTry < MQTT_RETRY_MS) return;
  lastMqttTry = now;

  String clientId = "esp32-" NIM "-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  Serial.print("[MQTT] Menghubungkan ke broker... ");
  if (mqtt.connect(clientId.c_str())) {
    Serial.println("OK");
    mqtt.subscribe(TOPIC_RELAY);
    mqtt.subscribe(TOPIC_PWM);
    publishStatus();
  } else {
    Serial.println("gagal, rc=" + String(mqtt.state()));
  }
}

// ================= SETUP & LOOP =================
void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  applyRelay(false);               // mulai dalam keadaan mati
  PWM_SETUP();
  PWM_WRITE(0);
  dht.begin();

  connectWifi();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    delay(500);
    return;                        // setAutoReconnect akan menyambung ulang
  }
  ensureMqtt();
  mqtt.loop();

  unsigned long now = millis();
  if (mqtt.connected() && now - lastPublish >= INTERVAL_MS) {
    lastPublish = now;
    float t = dht.readTemperature();
    if (isnan(t)) {
      Serial.println("[SENSOR] Gagal membaca DHT22");
    } else {
      char buf[10];
      snprintf(buf, sizeof(buf), "%.1f", t);
      mqtt.publish(TOPIC_SUHU, buf);
      Serial.println(String("[SENSOR] Suhu: ") + buf + " C");
    }
  }
}
