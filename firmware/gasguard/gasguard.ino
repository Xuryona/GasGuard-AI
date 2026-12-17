// ESP32S | RGB LED | Gas Sensor QM-9 | Buzzer | WiFi | Telegram
// ESP32 Arduino core 3.x API

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

// Wi-Fi и Telegram: значения в secrets.h (не публикуется, см. secrets.example.h)
#include "secrets.h"

// Пины
#define PIN_RED      25
#define PIN_GREEN    26
#define PIN_BLUE     27
#define PIN_BUZZER   33
#define PIN_GAS_A0   34   // аналоговый выход QM-9
#define PIN_GAS_D0   32   // цифровой выход QM-9 (LOW = газ обнаружен)

// Пороги газа (0–4095, 12-bit ADC)
#define THRESHOLD_WARN   1500
#define THRESHOLD_DANGER 2500

#define PWM_FREQ 5000
#define PWM_RES  8   // 8 бит → 0–255

enum GasState { STATE_OK, STATE_WARN, STATE_DANGER };
GasState lastState = STATE_OK;

void setRGB(uint8_t r, uint8_t g, uint8_t b) {
  ledcWrite(PIN_RED,   r);
  ledcWrite(PIN_GREEN, g);
  ledcWrite(PIN_BLUE,  b);
}

void sendTelegram(String message) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[TG] WiFi not connected, skip");
    return;
  }

  for (int i = 0; i < CHAT_COUNT; i++) {
    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;
    String url = "https://api.telegram.org/bot" + String(BOT_TOKEN) + "/sendMessage";

    http.begin(client, url);
    http.addHeader("Content-Type", "application/json");

    String body = "{\"chat_id\":\"" + CHAT_IDS[i] + "\",\"text\":\"" + message + "\"}";
    int httpCode = http.POST(body);
    String response = http.getString();
    http.end();

    Serial.print("[TG] chat ");
    Serial.print(CHAT_IDS[i]);
    Serial.print(" → HTTP ");
    Serial.println(httpCode);
    if (httpCode != 200) {
      Serial.println(response);
    }
  }
}

void setup() {
  Serial.begin(115200);

  ledcAttach(PIN_RED,    PWM_FREQ, PWM_RES);
  ledcAttach(PIN_GREEN,  PWM_FREQ, PWM_RES);
  ledcAttach(PIN_BLUE,   PWM_FREQ, PWM_RES);
  pinMode(PIN_GAS_D0, INPUT);
  pinMode(PIN_BUZZER, OUTPUT);

  setRGB(0, 0, 255);  // синий
  delay(500);
  setRGB(0, 0, 0);
  digitalWrite(PIN_BUZZER, LOW);

  // WiFi connection
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected: " + WiFi.localIP().toString());

  sendTelegram("MQ-9 Gas Sensor online");
}

void loop() {
  int  gasValue    = analogRead(PIN_GAS_A0);
  bool gasDetected = (digitalRead(PIN_GAS_D0) == LOW);  // LOW = газ есть
  digitalWrite(PIN_BUZZER, LOW);
  Serial.print("Gas A0: ");
  Serial.print(gasValue);
  Serial.print("  D0: ");
  Serial.println(gasDetected ? "GAS!" : "OK");

  GasState currentState;

  if (gasValue >= THRESHOLD_DANGER) {
    // Опасно — красный + непрерывный сигнал
    currentState = STATE_DANGER;
    setRGB(255, 0, 0);
    digitalWrite(PIN_BUZZER, HIGH);
    delay(200);
    digitalWrite(PIN_BUZZER, LOW);
    delay(100);

  } else if (gasValue >= THRESHOLD_WARN && (gasValue < THRESHOLD_DANGER)) {
    // Предупреждение — жёлтый + редкие пики
    currentState = STATE_WARN;
    setRGB(255, 80, 0);
    digitalWrite(PIN_BUZZER, HIGH);
    delay(700);
    digitalWrite(PIN_BUZZER, LOW);
    delay(300);

  } else if (gasValue < THRESHOLD_WARN) {
    // Норма — зелёный, тишина
    currentState = STATE_OK;
    setRGB(0, 255, 0);
    delay(500);
  }

  // Send Telegram only on state change
  if (currentState != lastState) {
    String statusStr;
    if (currentState == STATE_DANGER)    statusStr = "DANGER";
    else if (currentState == STATE_WARN) statusStr = "WARNING";
    else                                 statusStr = "Normal";

    String msg = "Gas Sensor Update\\n";
    msg += "Value (A0): " + String(gasValue) + "\\n";
    msg += "Digital (D0): " + String(gasDetected ? "GAS DETECTED" : "OK") + "\\n";
    msg += "Status: " + statusStr;

    sendTelegram(msg);
    lastState = currentState;
  }
}
