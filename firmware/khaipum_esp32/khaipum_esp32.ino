/*
 * =====================================================================
 *  KhaiPum IoT — ระบบเลี้ยงไข่ผำ (Wolffia) ขนาดเล็กด้วย ESP32
 * =====================================================================
 *  เซนเซอร์ : DS18B20 (อุณหภูมิน้ำ), DHT22 (อากาศ), pH, TDS/EC,
 *            BH1750 (แสง), ลูกลอย (ระดับน้ำ)
 *  ควบคุม   : ปั๊มลม, ปั๊มหมุนเวียน, ไฟ LED, ปั๊มเติมน้ำ, พัดลม
 *  ติดต่อ   : เว็บแดชบอร์ดในเครื่อง (http://khaipum.local) + Telegram
 *
 *  ไลบรารีที่ต้องติดตั้ง (Arduino Library Manager):
 *    - OneWire                 (Paul Stoffregen)
 *    - DallasTemperature       (Miles Burton)
 *    - DHT sensor library      (Adafruit) + Adafruit Unified Sensor
 *    - BH1750                  (Christopher Laws)
 *  บอร์ด: "ESP32 Dev Module" (esp32 by Espressif Systems)
 * =====================================================================
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <DHT.h>
#include <BH1750.h>
#include <time.h>

#include "config.h"
#include "webpage.h"

// ---------------------------------------------------------------------
//  อุปกรณ์ที่ควบคุม (Actuators)
// ---------------------------------------------------------------------
enum Mode : uint8_t { MODE_AUTO = 0, MODE_ON, MODE_OFF };
const char *MODE_NAMES[] = {"auto", "on", "off"};

struct Actuator {
  const char *id;
  const char *name;
  int pin;
  Mode mode;
  bool autoState;          // สถานะที่ลอจิกอัตโนมัติต้องการ
  bool state;              // สถานะจริงที่สั่งออกไป
  unsigned long modeSince; // เวลาที่เปลี่ยนโหมดล่าสุด
};

enum { A_AIR, A_CIRC, A_LED, A_FILL, A_FAN, A_COUNT };

Actuator acts[A_COUNT] = {
  {"air",  "ปั๊มลม",         PIN_RELAY_AIR,  MODE_AUTO, false, false, 0},
  {"circ", "ปั๊มหมุนเวียน",   PIN_RELAY_CIRC, MODE_AUTO, false, false, 0},
  {"led",  "ไฟ LED",         PIN_RELAY_LED,  MODE_AUTO, false, false, 0},
  {"fill", "ปั๊มเติมน้ำ",     PIN_RELAY_FILL, MODE_AUTO, false, false, 0},
  {"fan",  "พัดลม",          PIN_RELAY_FAN,  MODE_AUTO, false, false, 0},
};

// ---------------------------------------------------------------------
//  เซนเซอร์
// ---------------------------------------------------------------------
OneWire oneWire(PIN_DS18B20);
DallasTemperature ds(&oneWire);
DHT dht(PIN_DHT, DHT22);
BH1750 lightMeter;
bool bhOk = false;

struct Readings {
  float waterTemp = NAN;
  float airTemp = NAN;
  float humidity = NAN;
  float ph = NAN;
  float phVolt = NAN;
  float tds = NAN;   // ppm
  float ec = NAN;    // mS/cm
  float lux = NAN;
  bool waterLow = false;
  unsigned long waterLowSince = 0;
} rd;

// ---------------------------------------------------------------------
//  สถานะระบบ
// ---------------------------------------------------------------------
WebServer server(80);
bool fillLockout = false;      // ล็อกปั๊มเติมน้ำเมื่อเติมนานผิดปกติ
unsigned long lastSensorMs = 0;
unsigned long lastWifiCheckMs = 0;

enum { AL_TEMP_HIGH, AL_TEMP_LOW, AL_PH_LOW, AL_PH_HIGH, AL_TDS_LOW,
       AL_TDS_HIGH, AL_WATER_LOW, AL_FILL_FAIL, AL_SENSOR, AL_COUNT };
struct AlertState { bool active; unsigned long lastSent; String msg; };
AlertState alerts[AL_COUNT];

// =====================================================================
//  Utilities
// =====================================================================
bool timeValid() { return time(nullptr) > 1700000000; }

int minutesOfDay() {
  if (!timeValid()) return -1;
  struct tm t;
  if (!getLocalTime(&t, 10)) return -1;
  return t.tm_hour * 60 + t.tm_min;
}

String timeString() {
  if (!timeValid()) return "--";
  struct tm t;
  if (!getLocalTime(&t, 10)) return "--";
  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
  return String(buf);
}

String jnum(float v, int d = 1) { return isnan(v) ? String("null") : String(v, d); }
String fnum(float v, int d = 1) { return isnan(v) ? String("--") : String(v, d); }

String urlEncode(const String &s) {
  String o;
  o.reserve(s.length() * 3);
  char buf[4];
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = (uint8_t)s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      o += (char)c;
    } else {
      snprintf(buf, sizeof(buf), "%%%02X", c);
      o += buf;
    }
  }
  return o;
}

// อ่าน ADC หลายครั้ง ตัดค่าสุดโต่งทิ้ง แล้วเฉลี่ย (คืนค่าเป็นโวลต์)
float readAdcVolts(int pin) {
  const int N = 21;
  uint32_t v[N];
  for (int i = 0; i < N; i++) {
    v[i] = analogReadMilliVolts(pin);
    delay(2);
  }
  for (int i = 1; i < N; i++) {            // insertion sort
    uint32_t k = v[i];
    int j = i - 1;
    while (j >= 0 && v[j] > k) { v[j + 1] = v[j]; j--; }
    v[j + 1] = k;
  }
  uint32_t sum = 0;
  for (int i = 5; i < N - 5; i++) sum += v[i];
  return sum / (float)(N - 10) / 1000.0f;
}

// =====================================================================
//  Telegram
// =====================================================================
void sendTelegram(const String &msg) {
  Serial.println("[NOTIFY] " + msg);
  if (strlen(TG_BOT_TOKEN) == 0 || strlen(TG_CHAT_ID) == 0) return;
  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClientSecure client;
  client.setInsecure();  // ไม่ตรวจใบรับรอง (ง่ายสำหรับงานต้นแบบ)
  HTTPClient http;
  http.setTimeout(5000);
  String url = String("https://api.telegram.org/bot") + TG_BOT_TOKEN +
               "/sendMessage?chat_id=" + TG_CHAT_ID + "&text=" + urlEncode(msg);
  if (http.begin(client, url)) {
    int code = http.GET();
    Serial.printf("[TG] HTTP %d\n", code);
    http.end();
  }
}

// =====================================================================
//  การอ่านเซนเซอร์
// =====================================================================
void readWaterTemp() {
  float t = ds.getTempCByIndex(0);         // ค่าจากรอบที่แล้ว (non-blocking)
  rd.waterTemp = (t == DEVICE_DISCONNECTED_C || t < -20 || t > 60) ? NAN : t;
  ds.requestTemperatures();                // สั่งแปลงค่ารอบถัดไป
}

void readAir() {
  rd.airTemp = dht.readTemperature();
  rd.humidity = dht.readHumidity();
}

void readPh() {
  float vAdc = readAdcVolts(PIN_PH);
  if (vAdc < 0.05f || vAdc > 3.2f) { rd.ph = NAN; rd.phVolt = NAN; return; }
  float v = vAdc / PH_DIVIDER_RATIO;       // แรงดันจริงที่ขา Po ของโมดูล
  rd.phVolt = v;
  float ph = PH_CAL_PH7 + (v - PH_CAL_V7) * (4.0f - PH_CAL_PH7) / (PH_CAL_V4 - PH_CAL_V7);
  rd.ph = constrain(ph, 0.0f, 14.0f);
}

void readTds() {
  // จ่ายไฟให้ TDS เฉพาะตอนวัด → ลดการรบกวนโพรบ pH และลดการกัดกร่อนขั้วโพรบ
  if (PIN_TDS_POWER >= 0) { digitalWrite(PIN_TDS_POWER, HIGH); delay(TDS_WARMUP_MS); }
  float v = readAdcVolts(PIN_TDS);
  if (PIN_TDS_POWER >= 0) digitalWrite(PIN_TDS_POWER, LOW);

  float t = isnan(rd.waterTemp) ? 25.0f : rd.waterTemp;
  float cv = v / (1.0f + 0.02f * (t - 25.0f));   // ชดเชยอุณหภูมิ
  float tds = (133.42f * cv * cv * cv - 255.86f * cv * cv + 857.39f * cv) * 0.5f * TDS_K;
  if (tds < 0) tds = 0;
  rd.tds = tds;
  rd.ec = tds * 2.0f / 1000.0f;                  // ppm(500) → mS/cm
}

void readLight() {
  if (!bhOk) { rd.lux = NAN; return; }
  float l = lightMeter.readLightLevel();
  rd.lux = (l < 0) ? NAN : l;
}

// อ่านลูกลอยทุกรอบ loop พร้อม debounce เพื่อให้หยุดเติมน้ำได้ทันที
void readFloat() {
  static unsigned long changeSince = 0;
  bool rawLow = digitalRead(PIN_FLOAT) == FLOAT_LOW_LEVEL;
  if (rawLow != rd.waterLow) {
    if (changeSince == 0) changeSince = millis() | 1;
    else if (millis() - changeSince >= FLOAT_DEBOUNCE_MS) {
      rd.waterLow = rawLow;
      rd.waterLowSince = rawLow ? millis() : 0;
      changeSince = 0;
    }
  } else {
    changeSince = 0;
  }
}

void readSensors() {
  readWaterTemp();
  readAir();
  readLight();
  readPh();    // อ่าน pH ก่อน ขณะ TDS ยังไม่มีไฟ
  readTds();
}

// =====================================================================
//  ลอจิกควบคุมอัตโนมัติ
// =====================================================================
void controlLogic() {
  unsigned long now = millis();

  // 1) ปั๊มลม: เปิด/ปิดเป็นรอบ (ไข่ผำชอบน้ำนิ่ง ไม่ควรเป่าแรงตลอด)
  if (AIR_OFF_MIN == 0) {
    acts[A_AIR].autoState = true;
  } else {
    unsigned long period = (AIR_ON_MIN + AIR_OFF_MIN) * 60000UL;
    acts[A_AIR].autoState = (now % period) < AIR_ON_MIN * 60000UL;
  }

  // 2) ปั๊มหมุนเวียน: ทำงานช่วงสั้น ๆ ทุกชั่วโมง (เหลื่อมเวลาครึ่งรอบจากปั๊มลม)
  {
    unsigned long period = CIRC_PERIOD_MIN * 60000UL;
    unsigned long phase = (now + period / 2) % period;
    acts[A_CIRC].autoState = phase < CIRC_ON_MIN * 60000UL;
  }

  // 3) ไฟ LED: ตามตารางเวลา (ต้องซิงก์เวลา NTP ได้ก่อน)
  {
    int m = minutesOfDay();
    int onM = LED_ON_HOUR * 60, offM = LED_OFF_HOUR * 60;
    bool on = false;
    if (m >= 0) on = (onM < offM) ? (m >= onM && m < offM) : (m >= onM || m < offM);
    acts[A_LED].autoState = on;
  }

  // 4) ปั๊มเติมน้ำ: state machine พร้อม timeout กันน้ำล้น/ปั๊มทำงานแห้ง
  {
    static bool filling = false;
    static unsigned long fillStart = 0, lastFillEnd = 0;
    if (fillLockout) {
      filling = false;
    } else if (!filling) {
      bool intervalOk = (lastFillEnd == 0) || (now - lastFillEnd >= FILL_MIN_INTERVAL_MIN * 60000UL);
      if (rd.waterLow && intervalOk) { filling = true; fillStart = now; }
    } else {
      if (!rd.waterLow) {
        filling = false; lastFillEnd = now;
      } else if (now - fillStart >= FILL_MAX_SEC * 1000UL) {
        filling = false; lastFillEnd = now; fillLockout = true;
        sendTelegram("⛔ ไข่ผำ: เติมน้ำนานเกิน " + String(FILL_MAX_SEC) +
                     " วินาทีแต่ระดับน้ำยังไม่ถึง — ล็อกปั๊มเติมน้ำแล้ว ตรวจถังสำรอง/ท่อรั่ว แล้วกดปลดล็อกบนเว็บ");
      }
    }
    acts[A_FILL].autoState = filling;
  }

  // 5) พัดลม: ควบคุมอุณหภูมิแบบมี hysteresis
  {
    static bool fanOn = false;
    float t = !isnan(rd.waterTemp) ? rd.waterTemp : rd.airTemp;
    if (!isnan(t)) {
      if (t >= FAN_ON_TEMP) fanOn = true;
      else if (t <= FAN_OFF_TEMP) fanOn = false;
    }
    acts[A_FAN].autoState = fanOn;
  }

  // ความปลอดภัย: สั่งเปิดปั๊มเติมน้ำด้วยมือได้ไม่เกิน FILL_MAX_SEC แล้วกลับเป็น AUTO
  if (acts[A_FILL].mode == MODE_ON && now - acts[A_FILL].modeSince >= FILL_MAX_SEC * 1000UL) {
    acts[A_FILL].mode = MODE_AUTO;
  }
}

void writeRelay(int pin, bool on) {
  if (pin < 0) return;
  digitalWrite(pin, (on != RELAY_ACTIVE_LOW) ? HIGH : LOW);
}

void applyOutputs() {
  for (int i = 0; i < A_COUNT; i++) {
    Actuator &a = acts[i];
    bool s = (a.mode == MODE_AUTO) ? a.autoState : (a.mode == MODE_ON);
    if (s != a.state) {
      a.state = s;
      writeRelay(a.pin, s);
      Serial.printf("[RELAY] %s -> %s (%s)\n", a.id, s ? "ON" : "OFF", MODE_NAMES[a.mode]);
    }
  }
}

// =====================================================================
//  การแจ้งเตือน
// =====================================================================
void evalAlert(int id, bool cond, const String &msg) {
  alerts[id].active = cond;
  if (!cond) return;
  alerts[id].msg = msg;
  if (millis() < ALERT_STARTUP_DELAY_MS) return;
  if (alerts[id].lastSent == 0 || millis() - alerts[id].lastSent >= ALERT_COOLDOWN_MIN * 60000UL) {
    alerts[id].lastSent = millis();
    sendTelegram("⚠️ ไข่ผำ: " + msg);
  }
}

void checkAlerts() {
  float t = rd.waterTemp, p = rd.ph, d = rd.tds;
  evalAlert(AL_TEMP_HIGH, !isnan(t) && t > WATER_TEMP_MAX, "น้ำร้อนเกินไป " + fnum(t) + "°C (ควร ≤ " + String(WATER_TEMP_MAX, 0) + ")");
  evalAlert(AL_TEMP_LOW,  !isnan(t) && t < WATER_TEMP_MIN, "น้ำเย็นเกินไป " + fnum(t) + "°C (ควร ≥ " + String(WATER_TEMP_MIN, 0) + ")");
  evalAlert(AL_PH_LOW,    !isnan(p) && p < PH_MIN, "pH ต่ำ " + fnum(p, 2) + " (ควร " + String(PH_MIN, 1) + "-" + String(PH_MAX, 1) + ")");
  evalAlert(AL_PH_HIGH,   !isnan(p) && p > PH_MAX, "pH สูง " + fnum(p, 2) + " (ควร " + String(PH_MIN, 1) + "-" + String(PH_MAX, 1) + ")");
  evalAlert(AL_TDS_LOW,   !isnan(d) && d < TDS_MIN, "ธาตุอาหารต่ำ TDS " + fnum(d, 0) + " ppm — ควรเติมปุ๋ย");
  evalAlert(AL_TDS_HIGH,  !isnan(d) && d > TDS_MAX, "TDS สูง " + fnum(d, 0) + " ppm — ควรเปลี่ยน/เจือจางน้ำ");
  evalAlert(AL_WATER_LOW, rd.waterLow && rd.waterLowSince &&
                          millis() - rd.waterLowSince > WATER_LOW_ALERT_MIN * 60000UL,
            "ระดับน้ำต่ำค้างนานเกิน " + String(WATER_LOW_ALERT_MIN) + " นาที");
  evalAlert(AL_FILL_FAIL, fillLockout, "ปั๊มเติมน้ำถูกล็อก (เติมนานผิดปกติ)");
  evalAlert(AL_SENSOR,    isnan(rd.waterTemp) || isnan(rd.ph),
            String("เซนเซอร์ผิดปกติ:") + (isnan(rd.waterTemp) ? " อุณหภูมิน้ำ" : "") + (isnan(rd.ph) ? " pH" : ""));
}

String summaryText() {
  String s = "🌱 สรุปบ่อไข่ผำ " + timeString() + "\n";
  s += "น้ำ " + fnum(rd.waterTemp) + "°C | อากาศ " + fnum(rd.airTemp) + "°C " + fnum(rd.humidity, 0) + "%\n";
  s += "pH " + fnum(rd.ph, 2) + " | TDS " + fnum(rd.tds, 0) + " ppm (EC " + fnum(rd.ec, 2) + ")\n";
  s += "แสง " + fnum(rd.lux, 0) + " lux | ระดับน้ำ " + (rd.waterLow ? "ต่ำ" : "ปกติ");
  return s;
}

void dailyReport() {
  if (DAILY_REPORT_HOUR < 0 || !timeValid()) return;
  static int lastDay = -1;
  struct tm t;
  if (!getLocalTime(&t, 10)) return;
  if (t.tm_hour == DAILY_REPORT_HOUR && t.tm_yday != lastDay) {
    lastDay = t.tm_yday;
    sendTelegram(summaryText());
  }
}

// =====================================================================
//  Web server / REST API
// =====================================================================
void handleRoot() { server.send(200, "text/html; charset=utf-8", INDEX_HTML); }

void handleStatus() {
  String j;
  j.reserve(1800);
  j += "{\"time\":\"" + timeString() + "\"";
  j += ",\"uptime\":" + String(millis() / 1000);
  j += ",\"rssi\":" + String(WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
  j += ",\"sensors\":{";
  j += "\"waterTemp\":" + jnum(rd.waterTemp);
  j += ",\"airTemp\":" + jnum(rd.airTemp);
  j += ",\"humidity\":" + jnum(rd.humidity, 0);
  j += ",\"ph\":" + jnum(rd.ph, 2);
  j += ",\"phVolt\":" + jnum(rd.phVolt, 3);
  j += ",\"tds\":" + jnum(rd.tds, 0);
  j += ",\"ec\":" + jnum(rd.ec, 2);
  j += ",\"lux\":" + jnum(rd.lux, 0);
  j += String(",\"waterLow\":") + (rd.waterLow ? "true" : "false");
  j += "},\"actuators\":[";
  for (int i = 0; i < A_COUNT; i++) {
    if (acts[i].pin < 0) continue;
    if (j[j.length() - 1] == '}') j += ",";
    j += String("{\"id\":\"") + acts[i].id + "\",\"name\":\"" + acts[i].name +
         "\",\"mode\":\"" + MODE_NAMES[acts[i].mode] + "\",\"state\":" + (acts[i].state ? "true" : "false") + "}";
  }
  j += String("],\"fillLockout\":") + (fillLockout ? "true" : "false");
  j += ",\"alerts\":[";
  bool first = true;
  for (int i = 0; i < AL_COUNT; i++) {
    if (!alerts[i].active) continue;
    if (!first) j += ",";
    j += "\"" + alerts[i].msg + "\"";
    first = false;
  }
  j += "],\"limits\":{";
  j += "\"tMin\":" + String(WATER_TEMP_MIN, 1) + ",\"tMax\":" + String(WATER_TEMP_MAX, 1);
  j += ",\"phMin\":" + String(PH_MIN, 1) + ",\"phMax\":" + String(PH_MAX, 1);
  j += ",\"tdsMin\":" + String(TDS_MIN, 0) + ",\"tdsMax\":" + String(TDS_MAX, 0);
  j += "}}";
  server.send(200, "application/json; charset=utf-8", j);
}

void handleSet() {
  String dev = server.arg("dev"), m = server.arg("mode");
  int idx = -1;
  for (int i = 0; i < A_COUNT; i++) if (dev == acts[i].id && acts[i].pin >= 0) idx = i;
  Mode mode = MODE_AUTO;
  if (m == "auto") mode = MODE_AUTO;
  else if (m == "on") mode = MODE_ON;
  else if (m == "off") mode = MODE_OFF;
  else idx = -1;
  if (idx < 0) { server.send(400, "text/plain", "bad dev/mode"); return; }
  acts[idx].mode = mode;
  acts[idx].modeSince = millis();
  applyOutputs();
  handleStatus();
}

void handleResetFill() {
  fillLockout = false;
  handleStatus();
}

// =====================================================================
//  WiFi
// =====================================================================
void setupWiFi() {
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting WiFi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) { delay(500); Serial.print("."); }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi OK  IP: %s  (http://%s.local)\n", WiFi.localIP().toString().c_str(), HOSTNAME);
  } else {
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID, AP_PASS);
    Serial.printf("WiFi FAIL -> AP \"%s\"  http://%s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
  }
  configTzTime(TZ_INFO, NTP_SERVER);
  if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
}

void wifiWatchdog() {
  if (millis() - lastWifiCheckMs < 30000) return;
  lastWifiCheckMs = millis();
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi reconnect...");
    WiFi.reconnect();
  }
}

// =====================================================================
//  setup / loop
// =====================================================================
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== KhaiPum IoT (Wolffia farm) ===");

  // ตั้งรีเลย์เป็น OFF ก่อนเปิดเป็น OUTPUT เพื่อไม่ให้รีเลย์กระตุกตอนบูต
  for (int i = 0; i < A_COUNT; i++) {
    if (acts[i].pin < 0) continue;
    writeRelay(acts[i].pin, false);
    pinMode(acts[i].pin, OUTPUT);
    writeRelay(acts[i].pin, false);
  }
  if (PIN_TDS_POWER >= 0) { pinMode(PIN_TDS_POWER, OUTPUT); digitalWrite(PIN_TDS_POWER, LOW); }
  pinMode(PIN_FLOAT, INPUT_PULLUP);
  analogReadResolution(12);

  ds.begin();
  ds.setWaitForConversion(false);
  ds.requestTemperatures();
  dht.begin();
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  bhOk = lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE);
  Serial.printf("DS18B20 found: %d | BH1750: %s\n", ds.getDeviceCount(), bhOk ? "OK" : "not found");

  setupWiFi();

  server.on("/", handleRoot);
  server.on("/api/status", handleStatus);
  server.on("/api/set", handleSet);
  server.on("/api/reset_fill", handleResetFill);
  server.onNotFound([]() { server.send(404, "text/plain", "not found"); });
  server.begin();

  delay(800);   // รอ DS18B20 แปลงค่าครั้งแรก
  readSensors();
}

void loop() {
  server.handleClient();
  readFloat();

  if (millis() - lastSensorMs >= SENSOR_INTERVAL_MS) {
    lastSensorMs = millis();
    readSensors();
    checkAlerts();
    dailyReport();
    Serial.println(summaryText());
  }

  controlLogic();
  applyOutputs();
  wifiWatchdog();
}
