// Kizil Alarm — ESP32-CAM (AI-Thinker, OV2640) yangin/alev sensoru
//
// Arduino IDE ayarlari:
//   Board:  AI Thinker ESP32-CAM
//   Upload Speed: 115200
//   Partition Scheme: Huge APP (3MB No OTA / 1MB SPIFFS)
//   Flash Frequency: 40MHz, Flash Mode: QIO
//
// Donanim:
//   GPIO 13 -> Alev sensoru DOUT (modulun VCC=3.3V, GND=GND)
//   GPIO  4 -> Beyaz flas LED (board uzerinde)
//   AP:  SSID "KizilAlarm" / pass "12345678" / 192.168.4.1

#include <WiFi.h>
#include <WebServer.h>
#include "esp_camera.h"
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

#include "web_assets.h"

// ---- AI-Thinker ESP32-CAM kamera pin haritasi ----
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

#define PIN_FLAME 12
#define PIN_FLASH  4

// Sensorun aktif seviyesi. Cogu KY-026 modulunde DOUT alev varken LOW olur.
// Modulun terstirse FLAME_ACTIVE_LEVEL'i HIGH yap.
#define FLAME_ACTIVE_LEVEL LOW

#define ALARM_COOLDOWN_MS 5000UL
#define MAX_PHOTOS         5
#define MAX_LOGS          20

static const char* AP_SSID = "KizilAlarm";

WebServer server(80);

// ---- alarm fotograf halka tamponu ----
struct AlarmPhoto {
  uint8_t* buf;
  size_t   len;
  uint32_t ts;
};
static AlarmPhoto photos[MAX_PHOTOS] = {};
static int        photoHead  = 0;   // bir sonraki yazim indeksi
static int        photoCount = 0;

// ---- olay sayaci / cooldown ----
static uint32_t alarmCount  = 0;
static uint32_t lastAlarmMs = 0;
static bool     hadAlarmEver = false;

// ---- non-blocking flas LED dizisi ----
static int      flashRemaining  = 0;     // kalan ON/OFF gecisi
static uint32_t flashNextChange = 0;
static bool     flashOn         = false;

// ---- log halka tamponu ----
struct LogEntry {
  uint32_t ts;
  char     msg[40];
};
static LogEntry logs[MAX_LOGS] = {};
static int      logHead  = 0;
static int      logCount = 0;

static void addLog(const char* msg) {
  logs[logHead].ts = millis();
  strncpy(logs[logHead].msg, msg, sizeof(logs[logHead].msg) - 1);
  logs[logHead].msg[sizeof(logs[logHead].msg) - 1] = '\0';
  logHead = (logHead + 1) % MAX_LOGS;
  if (logCount < MAX_LOGS) logCount++;
  Serial.print("[LOG] "); Serial.println(msg);
}

static const LogEntry* getLog(int idx) {
  if (idx < 0 || idx >= logCount) return nullptr;
  int pos = (logHead - 1 - idx + MAX_LOGS) % MAX_LOGS;
  return &logs[pos];
}

static bool cameraOk = false;

// ---- kamera ----
static void initCamera() {
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk     = XCLK_GPIO_NUM;
  config.pin_pclk     = PCLK_GPIO_NUM;
  config.pin_vsync    = VSYNC_GPIO_NUM;
  config.pin_href     = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn     = PWDN_GPIO_NUM;
  config.pin_reset    = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.grab_mode    = CAMERA_GRAB_LATEST;

  if (psramFound()) {
    config.frame_size   = FRAMESIZE_VGA;     // 640x480
    config.jpeg_quality = 12;
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
  } else {
    config.frame_size   = FRAMESIZE_QVGA;    // 320x240
    config.jpeg_quality = 14;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Kamera baslatilamadi: 0x%x\n", err);
    cameraOk = false;
  } else {
    Serial.println("Kamera hazir.");
    cameraOk = true;
  }
}

static bool capturePhotoCopy(uint8_t** outBuf, size_t* outLen) {
  if (!cameraOk) return false;
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) return false;
  uint8_t* copy = (uint8_t*)ps_malloc(fb->len);
  if (!copy) copy = (uint8_t*)malloc(fb->len);
  if (!copy) { esp_camera_fb_return(fb); return false; }
  memcpy(copy, fb->buf, fb->len);
  *outBuf = copy;
  *outLen = fb->len;
  esp_camera_fb_return(fb);
  return true;
}

static void storeAlarmPhoto() {
  uint8_t* buf = nullptr; size_t len = 0;
  if (!capturePhotoCopy(&buf, &len)) {
    addLog("Foto cekilemedi");
    return;
  }
  // halka dolduysa eskiyi serbest birak
  if (photos[photoHead].buf) free(photos[photoHead].buf);
  photos[photoHead].buf = buf;
  photos[photoHead].len = len;
  photos[photoHead].ts  = millis();
  photoHead = (photoHead + 1) % MAX_PHOTOS;
  if (photoCount < MAX_PHOTOS) photoCount++;
}

static void triggerAlarm(const char* source) {
  alarmCount++;
  lastAlarmMs = millis();
  hadAlarmEver = true;
  storeAlarmPhoto();

  char msg[40];
  snprintf(msg, sizeof(msg), "ALARM (%s)", source);
  addLog(msg);

  // 3 yanip-sonme: 6 ON/OFF gecisi
  flashRemaining  = 6;
  flashNextChange = millis();
  flashOn         = false;
}

static void tickFlash() {
  if (flashRemaining == 0) {
    if (flashOn) { digitalWrite(PIN_FLASH, LOW); flashOn = false; }
    return;
  }
  if (millis() < flashNextChange) return;
  flashOn = !flashOn;
  digitalWrite(PIN_FLASH, flashOn ? HIGH : LOW);
  flashNextChange = millis() + 150;
  flashRemaining--;
}

// ---- HTTP handler'lar ----
static void handleRoot() {
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html", HTML_PAGE);
}

static void handleStatus() {
  uint32_t now = millis();
  bool flameNow = (digitalRead(PIN_FLAME) == FLAME_ACTIVE_LEVEL);
  int32_t cooldownLeft = 0;
  if (hadAlarmEver) {
    int32_t since = (int32_t)(now - lastAlarmMs);
    int32_t left  = (int32_t)ALARM_COOLDOWN_MS - since;
    if (left > 0) cooldownLeft = left;
  }

  String body = "{\"alarm\":";
  body += (flameNow ? "true" : "false");
  body += ",\"count\":";       body += alarmCount;
  body += ",\"photoCount\":";  body += photoCount;
  body += ",\"cooldownMs\":";  body += cooldownLeft;
  body += ",\"now\":";         body += now;
  body += ",\"logs\":[";
  for (int i = 0; i < logCount; i++) {
    const LogEntry* e = getLog(i);
    if (!e) break;
    if (i > 0) body += ",";
    body += "{\"ts\":";
    body += e->ts;
    body += ",\"msg\":\"";
    body += e->msg;
    body += "\"}";
  }
  body += "]}";

  server.sendHeader("Cache-Control", "no-cache");
  server.send(200, "application/json", body);
}

static void handleCapture() {
  if (!cameraOk) { server.send(503, "text/plain", "kamera yok"); return; }
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) { server.send(503, "text/plain", "frame yok"); return; }
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "image/jpeg", (const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb);
}

static void handleAlarmPhoto() {
  String uri = server.uri();              // "/alarm/N"
  int idx = uri.substring(7).toInt();
  if (idx < 0 || idx >= photoCount) { server.send(404, "text/plain", "yok"); return; }
  int pos = (photoHead - 1 - idx + MAX_PHOTOS) % MAX_PHOTOS;
  AlarmPhoto& p = photos[pos];
  if (!p.buf || p.len == 0) { server.send(404, "text/plain", "bos"); return; }
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "image/jpeg", (const char*)p.buf, p.len);
}

static void handleTest() {
  triggerAlarm("test");
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleClear() {
  for (int i = 0; i < MAX_PHOTOS; i++) {
    if (photos[i].buf) { free(photos[i].buf); photos[i].buf = nullptr; }
    photos[i].len = 0;
    photos[i].ts  = 0;
  }
  photoCount = 0;
  photoHead  = 0;
  alarmCount = 0;
  logCount   = 0;
  logHead    = 0;
  hadAlarmEver = false;
  lastAlarmMs  = 0;
  addLog("Alarmlar temizlendi");
  server.send(200, "application/json", "{\"ok\":true}");
}

// ---- setup / loop ----
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);  // brownout kapat (kamera akim cektiginde reset olmasin)
  Serial.begin(115200);
  delay(100);
  Serial.println("\nKizil Alarm basliyor...");

  pinMode(PIN_FLAME, INPUT_PULLUP);
  pinMode(PIN_FLASH, OUTPUT);
  digitalWrite(PIN_FLASH, LOW);

  initCamera();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID);
  Serial.print("AP SSID: "); Serial.println(AP_SSID);
  Serial.print("AP IP:   "); Serial.println(WiFi.softAPIP());

  server.on("/",           HTTP_GET,  handleRoot);
  server.on("/api/status", HTTP_GET,  handleStatus);
  server.on("/capture",    HTTP_GET,  handleCapture);
  server.on("/api/test",   HTTP_POST, handleTest);
  server.on("/api/clear",  HTTP_POST, handleClear);
  for (int i = 0; i < MAX_PHOTOS; i++) {
    String path = "/alarm/" + String(i);
    server.on(path.c_str(), HTTP_GET, handleAlarmPhoto);
  }

  server.begin();
  Serial.println("HTTP sunucu hazir.");
  addLog("Sistem hazir");
}

void loop() {
  server.handleClient();
  tickFlash();

  if (digitalRead(PIN_FLAME) == FLAME_ACTIVE_LEVEL) {
    uint32_t now = millis();
    if (!hadAlarmEver || (now - lastAlarmMs) >= ALARM_COOLDOWN_MS) {
      triggerAlarm("alev");
    }
  }
}
