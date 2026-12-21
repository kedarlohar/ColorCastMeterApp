// ===================================================================
//  ColorCast Microscope Camera — ESP32-CAM (AI-Thinker, OV2640)
//  Meter च्या "ColorCast-Meter" WiFi ला जोडतो, fixed IP 192.168.4.50
//    http://192.168.4.50:81/stream   MJPEG live (dashboard Microscope view)
//    http://192.168.4.50/capture     एक high-res JPEG
//    http://192.168.4.50/led?v=0..255  flash LED (microscope light)
//    http://192.168.4.50/res?f=vga|svga|xga|hd|sxga|uxga
//  सगळ्या responses ला CORS header आहे, त्यामुळे dashboard मधून photo save होतो.
//  Board: "AI Thinker ESP32-CAM"   Core: esp32 by Espressif 3.x
// ===================================================================
#include "esp_camera.h"
#include <WiFi.h>
#include "esp_http_server.h"

#define WIFI_SSID "ColorCast-Meter"
#define WIFI_PASS "colorcast1"
IPAddress CAM_IP(192, 168, 4, 50), GW(192, 168, 4, 1), MASK(255, 255, 255, 0);

// AI-Thinker pins
#define PWDN_GPIO_NUM 32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM 0
#define SIOD_GPIO_NUM 26
#define SIOC_GPIO_NUM 27
#define Y9_GPIO_NUM 35
#define Y8_GPIO_NUM 34
#define Y7_GPIO_NUM 39
#define Y6_GPIO_NUM 36
#define Y5_GPIO_NUM 21
#define Y4_GPIO_NUM 19
#define Y3_GPIO_NUM 18
#define Y2_GPIO_NUM 5
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM 23
#define PCLK_GPIO_NUM 22
#define LED_PIN 4          // on-board flash LED

httpd_handle_t webH = NULL, streamH = NULL;
static const char* BOUNDARY = "ccframe";

static void cors(httpd_req_t* r) {
  httpd_resp_set_hdr(r, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
}

static esp_err_t streamHandler(httpd_req_t* r) {
  cors(r);
  httpd_resp_set_type(r, "multipart/x-mixed-replace;boundary=ccframe");
  char part[96];
  while (true) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) { delay(5); continue; }
    int n = snprintf(part, sizeof part, "\r\n--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n", BOUNDARY, fb->len);
    esp_err_t e = httpd_resp_send_chunk(r, part, n);
    if (e == ESP_OK) e = httpd_resp_send_chunk(r, (const char*)fb->buf, fb->len);
    esp_camera_fb_return(fb);
    if (e != ESP_OK) break;        // client गेला
  }
  return ESP_OK;
}

static esp_err_t captureHandler(httpd_req_t* r) {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) { httpd_resp_send_500(r); return ESP_FAIL; }
  cors(r); httpd_resp_set_type(r, "image/jpeg");
  esp_err_t e = httpd_resp_send(r, (const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb); return e;
}

static int qint(httpd_req_t* r, const char* key, int def) {
  char q[64], v[16];
  if (httpd_req_get_url_query_str(r, q, sizeof q) == ESP_OK && httpd_query_key_value(q, key, v, sizeof v) == ESP_OK) return atoi(v);
  return def;
}
static esp_err_t ledHandler(httpd_req_t* r) {
  int v = constrain(qint(r, "v", 0), 0, 255);
  ledcWrite(LED_PIN, v);
  cors(r); return httpd_resp_sendstr(r, "ok");
}
static esp_err_t resHandler(httpd_req_t* r) {
  char q[64], f[12] = "svga";
  if (httpd_req_get_url_query_str(r, q, sizeof q) == ESP_OK) httpd_query_key_value(q, "f", f, sizeof f);
  framesize_t fs = FRAMESIZE_SVGA;
  if (!strcmp(f, "vga")) fs = FRAMESIZE_VGA; else if (!strcmp(f, "xga")) fs = FRAMESIZE_XGA;
  else if (!strcmp(f, "hd")) fs = FRAMESIZE_HD; else if (!strcmp(f, "sxga")) fs = FRAMESIZE_SXGA; else if (!strcmp(f, "uxga")) fs = FRAMESIZE_UXGA;
  esp_camera_sensor_get()->set_framesize(esp_camera_sensor_get(), fs);
  cors(r); return httpd_resp_sendstr(r, f);
}
static esp_err_t idHandler(httpd_req_t* r) { cors(r); return httpd_resp_sendstr(r, "ColorCast-Microscope"); }

void startServers() {
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.server_port = 80; c.ctrl_port = 32768;
  if (httpd_start(&webH, &c) == ESP_OK) {
    httpd_uri_t u1 = {"/capture", HTTP_GET, captureHandler, NULL}; httpd_register_uri_handler(webH, &u1);
    httpd_uri_t u2 = {"/led", HTTP_GET, ledHandler, NULL};         httpd_register_uri_handler(webH, &u2);
    httpd_uri_t u3 = {"/res", HTTP_GET, resHandler, NULL};         httpd_register_uri_handler(webH, &u3);
    httpd_uri_t u4 = {"/id", HTTP_GET, idHandler, NULL};           httpd_register_uri_handler(webH, &u4);
  }
  c.server_port = 81; c.ctrl_port = 32769;
  if (httpd_start(&streamH, &c) == ESP_OK) {
    httpd_uri_t s = {"/stream", HTTP_GET, streamHandler, NULL}; httpd_register_uri_handler(streamH, &s);
  }
}

void setup() {
  Serial.begin(115200);
  ledcAttach(LED_PIN, 5000, 8); ledcWrite(LED_PIN, 0);

  camera_config_t cfg = {};
  cfg.ledc_channel = LEDC_CHANNEL_1; cfg.ledc_timer = LEDC_TIMER_1;
  cfg.pin_d0 = Y2_GPIO_NUM; cfg.pin_d1 = Y3_GPIO_NUM; cfg.pin_d2 = Y4_GPIO_NUM; cfg.pin_d3 = Y5_GPIO_NUM;
  cfg.pin_d4 = Y6_GPIO_NUM; cfg.pin_d5 = Y7_GPIO_NUM; cfg.pin_d6 = Y8_GPIO_NUM; cfg.pin_d7 = Y9_GPIO_NUM;
  cfg.pin_xclk = XCLK_GPIO_NUM; cfg.pin_pclk = PCLK_GPIO_NUM; cfg.pin_vsync = VSYNC_GPIO_NUM; cfg.pin_href = HREF_GPIO_NUM;
  cfg.pin_sccb_sda = SIOD_GPIO_NUM; cfg.pin_sccb_scl = SIOC_GPIO_NUM; cfg.pin_pwdn = PWDN_GPIO_NUM; cfg.pin_reset = RESET_GPIO_NUM;
  cfg.xclk_freq_hz = 20000000; cfg.pixel_format = PIXFORMAT_JPEG;
  cfg.frame_size = FRAMESIZE_SVGA;   // 800x600 live; photo साठी /res?f=uxga
  cfg.jpeg_quality = 10; cfg.fb_count = psramFound() ? 2 : 1;
  cfg.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  cfg.grab_mode = CAMERA_GRAB_LATEST;
  if (esp_camera_init(&cfg) != ESP_OK) { Serial.println("Camera init failed"); delay(3000); ESP.restart(); }
  sensor_t* s = esp_camera_sensor_get();
  s->set_vflip(s, 0); s->set_hmirror(s, 0);   // dashboard मध्ये Flip / 180° आहे

  WiFi.mode(WIFI_STA);
  WiFi.config(CAM_IP, GW, MASK);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Meter WiFi शोधत आहे");
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print('.'); }
  Serial.printf("\nConnected: http://%s:81/stream\n", WiFi.localIP().toString().c_str());
  startServers();
  for (int i = 0; i < 2; i++) { ledcWrite(LED_PIN, 20); delay(120); ledcWrite(LED_PIN, 0); delay(120); }  // ready blink
}

void loop() {
  // meter बंद-चालू झाला तर परत जोडा
  static uint32_t t = 0;
  if (millis() - t > 5000) { t = millis(); if (WiFi.status() != WL_CONNECTED) WiFi.reconnect(); }
  delay(50);
}
