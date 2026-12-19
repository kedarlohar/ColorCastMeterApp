// ===================================================================
//  ColorCast Smart Meter — ESP32 firmware v1
//  Board  : ESP32 Dev Module (DOIT DevKit V1)   Core: esp32 by Espressif 3.x
//  Libs   : ESP Async WebServer + Async TCP (ESP32Async), Adafruit ADS1X15,
//           ArduinoJson 7, LiquidCrystal I2C (Frank de Brabander)
//  Display: Android app / browser → ws://192.168.4.1/ws  (JSON protocol)
// ===================================================================
#include <WiFi.h>
#include <Wire.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <Adafruit_ADS1X15.h>
#include <LiquidCrystal_I2C.h>
#include "esp_sleep.h"
#include "config.h"
#include "index_html_gz.h"

// ------------------------------------------------------------------
Adafruit_ADS1115 ads;
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);
AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

bool hasADS = false, hasINA = false, hasLCD = false;

enum Mode { M_VDC, M_VAC, M_ADC, M_OHM, M_CONT, M_DIODE, M_CAP, M_HZ, M_TEMP, M_PWR, M_TESTER, M_SCOPE };
const char* MODE_ID[] = {"vdc","vac","adc","ohm","cont","diode","cap","hz","temp","pwr","tester","scope"};
const char* MODE_LCD[] = {"DC V","AC V","DC A","OHM","CONT","DIODE","CAP","FREQ","TEMP","POWER","TESTER","SCOPE"};
volatile Mode mode = M_VDC;

// commands from WebSocket (handled in loop, not in callback)
volatile bool reqTest = false, scopeRun = true, modeChanged = true;
volatile uint32_t scopeDtUs = 20;
volatile int autoOffMin = AUTO_OFF_MIN;
volatile bool logging = false;
uint32_t lastActivity = 0;

// latest values
float gVal = 0; bool gOL = false; bool gVP = false; String gRange = "Auto";
float vbat = 4.0f; int vpct = 80; bool charging = false, full = false;
float tcTemp = NAN, tcBoard = NAN; float lastI = 0, lastV = 0;

// ------------------------------------------------------------------
// helpers
void beep(int ms) { digitalWrite(PIN_BUZ, HIGH); delay(ms); digitalWrite(PIN_BUZ, LOW); }
void led(uint8_t r, uint8_t g, uint8_t b) { rgbLedWrite(PIN_LED, r, g, b); }

float adsVolts(int ch, int avg = 4) {
  if (!hasADS) return NAN;
  int32_t s = 0;
  for (int i = 0; i < avg; i++) s += ads.readADC_SingleEnded(ch);
  return ads.computeVolts(s / avg);
}

bool i2cPresent(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }

// ---------------- INA226 (direct registers, low-side shunt) -------
void inaWrite(uint8_t reg, uint16_t v) {
  Wire.beginTransmission(INA_ADDR); Wire.write(reg); Wire.write(v >> 8); Wire.write(v & 0xFF); Wire.endTransmission();
}
int16_t inaRead(uint8_t reg) {
  Wire.beginTransmission(INA_ADDR); Wire.write(reg); Wire.endTransmission(false);
  Wire.requestFrom((int)INA_ADDR, 2); if (Wire.available() < 2) return 0;
  return (int16_t)((Wire.read() << 8) | Wire.read());
}
float readCurrent() {                    // A
  if (!hasINA) return NAN;
  float vsh = inaRead(0x01) * 2.5e-6f;   // shunt voltage LSB 2.5 µV
  return vsh / SHUNT_OHM * I_CAL;
}

// ---------------- probe DC voltage (VΩ – COM) ---------------------
float readRef() { return adsVolts(ADS_REF, 2); }
float probeVoltage(int avg = 8) {
  float ref = readRef(), d = adsVolts(ADS_DIVA, avg);
  // divider biased at REF:  VPROBE = REF + (DIVA - REF) * (R1+R2)/R2
  return (ref + (d - ref) * DIV_GAIN) * V_CAL + V_OFFSET;
}

// ---------------- Ω path control -----------------------------------
void rangesOff() { pinMode(PIN_RNG1, INPUT); pinMode(PIN_RNG2, INPUT); pinMode(PIN_RNG3, INPUT); }
void k1(bool on) { digitalWrite(PIN_K1, on ? HIGH : LOW); }
void driveRange(int r) {                // r = 1..3, HIGH through that resistor
  rangesOff();
  int p = r == 1 ? PIN_RNG1 : r == 2 ? PIN_RNG2 : PIN_RNG3;
  pinMode(p, OUTPUT); digitalWrite(p, HIGH);
}
float rangeR(int r) { return r == 1 ? R_RNG1 : r == 2 ? R_RNG2 : R_RNG3; }

// external voltage check before/while using the Ω path
bool voltagePresent() {
  rangesOff(); delay(3);
  float v = probeVoltage(2);
  return fabsf(v) > V_PRESENT;
}

// Rx from one range. divider leak (R1+R2 to REF) corrected.
float ohmAt(int r, float* vout) {
  driveRange(r); delay(r == 3 ? 30 : 8);
  float vo = adsVolts(ADS_OHM, 4), ref = readRef();
  *vout = vo;
  float iR = (V_DRIVE - vo) / rangeR(r);
  float iDiv = (vo - ref) / (R1_DIV + R2_DIV);
  float i = iR - iDiv;
  if (i <= 1e-9f) return INFINITY;
  return vo / i - OHM_LEAD;
}

float measureOhm(bool* ol) {
  float v; int r = 2; float rx = ohmAt(r, &v);
  if (v < 0.30f) { r = 1; rx = ohmAt(r, &v); }
  else if (v > 3.0f) { r = 3; rx = ohmAt(r, &v); }
  gRange = r == 1 ? "1k range" : r == 2 ? "10k range" : "100k range";
  *ol = (r == 3 && v > 3.15f) || isinf(rx);
  return rx < 0 ? 0 : rx;
}

// capacitance: discharge, then time RC charge to 63.2% of Thevenin voltage
float measureCap(bool* ol) {
  *ol = false;
  const int rr[2] = {3, 1};             // 100k first (small C), then 1k (big C)
  for (int k = 0; k < 2; k++) {
    int r = rr[k];
    // discharge via 1k to GND
    rangesOff(); pinMode(PIN_RNG1, OUTPUT); digitalWrite(PIN_RNG1, LOW);
    uint32_t t0 = millis();
    while (analogReadMilliVolts(PIN_OHMF) > 8 && millis() - t0 < 4000) delay(1);
    delay(5);
    float Rr = rangeR(r), Rd = R1_DIV + R2_DIV + 5000.0f;
    float Rth = Rr * Rd / (Rr + Rd);
    float Vth = (V_DRIVE / Rr + 1.65f / Rd) * Rth;
    uint32_t target = (uint32_t)(Vth * 632.1f);  // mV
    uint32_t limit = (r == 3) ? 200000UL : 4000000UL; // µs
    rangesOff();
    int p = r == 1 ? PIN_RNG1 : PIN_RNG3;
    pinMode(p, OUTPUT);
    uint32_t start = micros(); digitalWrite(p, HIGH);
    uint32_t el = 0; bool hit = false;
    while ((el = micros() - start) < limit) {
      if (analogReadMilliVolts(PIN_OHMF) >= target) { hit = true; break; }
      if (r == 1 && el > 20000) delayMicroseconds(200);
    }
    rangesOff();
    pinMode(PIN_RNG1, OUTPUT); digitalWrite(PIN_RNG1, LOW);   // leave discharged
    if (hit) {
      gRange = r == 3 ? "100k charge" : "1k charge";
      float c = (el * 1e-6f) / Rth;
      if (r == 3 && el < 60) return 0;   // < ~0.6 nF : resolution limit
      return c;
    }
  }
  *ol = true; return 0;
}

// ---------------- frequency (ISR counter, reciprocal) --------------
volatile uint32_t fCount = 0, fFirst = 0, fLast = 0;
void IRAM_ATTR fISR() { uint32_t t = micros(); if (fCount == 0) fFirst = t; fLast = t; fCount++; }
float measureFreq(uint32_t gateMs = 500) {
  noInterrupts(); fCount = 0; interrupts();
  attachInterrupt(digitalPinToInterrupt(PIN_FREQ), fISR, RISING);
  delay(gateMs);
  detachInterrupt(digitalPinToInterrupt(PIN_FREQ));
  uint32_t n = fCount, a = fFirst, b = fLast;
  if (n < 2 || b == a) return 0;
  return (n - 1) * 1e6f / (float)(b - a);
}

// ---------------- AC RMS + scope (fast ESP ADC on DIVA) ------------
static uint16_t sbuf[1000];
float sampleScope(int n, uint32_t dtUs) {          // returns actual dt (µs)
  uint32_t t0 = micros(), next = t0;
  for (int i = 0; i < n; i++) {
    while ((int32_t)(micros() - next) < 0) {}
    sbuf[i] = analogReadMilliVolts(PIN_SCOPE);
    next += dtUs;
  }
  return (micros() - t0) / (float)n;
}
float measureACrms() {
  float dt = sampleScope(1000, 200);                 // 200 ms window
  double s = 0, s2 = 0;
  for (int i = 0; i < 1000; i++) { s += sbuf[i]; s2 += (double)sbuf[i] * sbuf[i]; }
  double mean = s / 1000, var = s2 / 1000 - mean * mean; if (var < 0) var = 0;
  (void)dt;
  return sqrt(var) / 1000.0 * DIV_GAIN * AC_CAL;
}

// ---------------- MAX31855 / MAX6675 ------------------------------
uint32_t tcRead(int bits) {
  uint32_t v = 0; digitalWrite(PIN_TC_CS, LOW); delayMicroseconds(2);
  for (int i = 0; i < bits; i++) { digitalWrite(PIN_TC_SCK, HIGH); delayMicroseconds(1);
    v = (v << 1) | digitalRead(PIN_TC_SO); digitalWrite(PIN_TC_SCK, LOW); delayMicroseconds(1); }
  digitalWrite(PIN_TC_CS, HIGH); return v;
}
void readTemp() {
#ifdef USE_MAX6675
  uint16_t v = tcRead(16);
  if (v & 0x4) { tcTemp = NAN; return; }
  tcTemp = (v >> 3) * 0.25f; tcBoard = NAN;
#else
  uint32_t v = tcRead(32);
  if (v == 0 || v == 0xFFFFFFFF || (v & 0x10000)) { tcTemp = NAN; }
  else { int16_t t = (v >> 18) & 0x3FFF; if (t & 0x2000) t |= 0xC000; tcTemp = t * 0.25f; }
  int16_t ib = (v >> 4) & 0x0FFF; if (ib & 0x800) ib |= 0xF000; tcBoard = ib * 0.0625f;
#endif
}

// ---------------- battery % + charging trend ----------------------
int liionPct(float v) {
  const float T[][2] = {{4.18,100},{4.10,92},{4.00,80},{3.90,66},{3.80,52},{3.70,38},{3.60,22},{3.50,12},{3.40,6},{3.30,2},{3.20,0}};
  if (v >= T[0][0]) return 100;
  for (int i = 1; i < 11; i++) if (v >= T[i][0]) {
    float f = (v - T[i][0]) / (T[i-1][0] - T[i][0]); return (int)(T[i][1] + f * (T[i-1][1] - T[i][1])); }
  return 0;
}
float vHist[12]; int vhN = 0; uint32_t vhT = 0; float vSmooth = 0;
void updateBattery() {
  float v = adsVolts(ADS_VBAT, 4) * VBAT_DIV; if (isnan(v)) return;
  vSmooth = vSmooth == 0 ? v : vSmooth * 0.9f + v * 0.1f; vbat = vSmooth; vpct = liionPct(vbat);
  if (millis() - vhT > 10000) {                       // every 10 s, 2 min history
    vhT = millis(); for (int i = 11; i > 0; i--) vHist[i] = vHist[i-1]; vHist[0] = vbat; if (vhN < 12) vhN++;
    if (vhN >= 12) {
      float d = vHist[0] - vHist[11];
      if (d > 0.015f) charging = true; else if (d < -0.005f) charging = false;
      full = vbat >= 4.18f && fabsf(d) < 0.005f && (charging || full);
      if (full) charging = false;
    }
  }
}

// ---------------- component tester --------------------------------
enum TPM { TZ, H680, L680, H470, L470 };
void tp(int i, TPM m) {
  pinMode(TP_470K[i], INPUT); pinMode(TP_680[i], INPUT);
  if (m == H680 || m == L680) { pinMode(TP_680[i], OUTPUT); digitalWrite(TP_680[i], m == H680); }
  if (m == H470 || m == L470) { pinMode(TP_470K[i], OUTPUT); digitalWrite(TP_470K[i], m == H470); }
}
void tpAllLow() { for (int i = 0; i < 3; i++) tp(i, L680); delay(20); for (int i = 0; i < 3; i++) tp(i, TZ); }
float smv(int i) { int s = 0; for (int k = 0; k < 4; k++) s += analogReadMilliVolts(TP_SENSE[i]); return s / 4.0f; }

struct PairR { float vd, ima; bool cond; };
PairR pairTest(int a, int b) {
  tpAllLow(); for (int i = 0; i < 3; i++) tp(i, TZ);
  tp(a, H680); tp(b, L680); delay(5);
  float va = smv(a), vb = smv(b);
  PairR r; r.vd = va - vb; r.ima = (3300 - va) / 680.0f; r.cond = r.ima > 0.05f;
  tp(a, TZ); tp(b, TZ); return r;
}
float hfe(int b, int c, int e, bool npn) {
  tpAllLow();
  if (npn) { tp(e, L680); tp(c, H680); tp(b, H470); }
  else     { tp(e, H680); tp(c, L680); tp(b, L470); }
  delay(5);
  float vb = smv(b), vc = smv(c);
  float ic = npn ? (3300 - vc) / 680.0f : vc / 680.0f;
  float ib = npn ? (3300 - vb) / 470000.0f : vb / 470000.0f;
  tpAllLow();
  return ib > 0 ? ic / ib : 0;
}
float capPair(int a, int b) {                         // F, via 470k
  tpAllLow(); tp(b, L680);
  pinMode(TP_470K[a], OUTPUT); uint32_t t0 = micros(); digitalWrite(TP_470K[a], HIGH);
  uint32_t el; bool hit = false;
  while ((el = micros() - t0) < 500000) if (analogReadMilliVolts(TP_SENSE[a]) >= 2086) { hit = true; break; }
  tpAllLow();
  if (!hit || el < 40) return 0;
  return el * 1e-6f / 470000.0f;
}
void runTester() {
  JsonDocument d; d["t"] = "tester"; JsonObject pins = d["pins"].to<JsonObject>();
  PairR P[3][3]; for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) if (a != b) P[a][b] = pairTest(a, b);
  char txt[80] = "";
  // two-diode patterns -> BJT
  for (int bpin = 0; bpin < 3; bpin++) {
    int x = (bpin + 1) % 3, y = (bpin + 2) % 3;
    bool npn = P[bpin][x].cond && P[bpin][y].cond && !P[x][bpin].cond && !P[y][bpin].cond;
    bool pnp = P[x][bpin].cond && P[y][bpin].cond && !P[bpin][x].cond && !P[bpin][y].cond;
    if (npn || pnp) {
      float h1 = hfe(bpin, x, y, npn), h2 = hfe(bpin, y, x, npn);
      int c = h1 >= h2 ? x : y, e = h1 >= h2 ? y : x; float h = max(h1, h2);
      float vbe = npn ? P[bpin][e].vd : P[e][bpin].vd;
      d["kind"] = npn ? "npn" : "pnp"; pins["B"] = bpin + 1; pins["C"] = c + 1; pins["E"] = e + 1;
      snprintf(txt, sizeof txt, "hFE %.0f · Vbe %.2f V", h, vbe / 1000);
      d["txt"] = txt; String s; serializeJson(d, s); ws.textAll(s); return;
    }
  }
  // count conducting unordered pairs
  int nc = 0, A = -1, B = -1;
  for (int a = 0; a < 3; a++) for (int b = a + 1; b < 3; b++) if (P[a][b].cond || P[b][a].cond) { nc++; A = a; B = b; }
  if (nc == 1) {
    PairR f = P[A][B], r = P[B][A];
    if (f.cond && r.cond) {
      if (f.vd < 20 && r.vd < 20) { d["kind"] = "short"; pins["1"] = A + 1; pins["2"] = B + 1; d["txt"] = "दोन pins short आहेत"; }
      else { float R = (f.vd / f.ima + r.vd / r.ima) / 2; d["kind"] = "res"; pins["1"] = A + 1; pins["2"] = B + 1;
             if (R >= 1000) snprintf(txt, sizeof txt, "%.2f kΩ", R / 1000); else snprintf(txt, sizeof txt, "%.1f Ω", R); d["txt"] = txt; }
    } else {
      int an = f.cond ? A : B, ka = f.cond ? B : A; float vf = (f.cond ? f : r).vd / 1000;
      int g = 3 - A - B;
      // MOSFET? charge gate, check reverse (D->S) conduction
      tpAllLow(); tp(g, H680); delay(5); tp(g, TZ); PairR on = pairTest(ka, an);
      tpAllLow(); tp(g, L680); delay(5); tp(g, TZ); PairR onp = pairTest(ka, an);
      if (on.cond && !onp.cond) { d["kind"] = "nmos"; pins["G"] = g + 1; pins["D"] = ka + 1; pins["S"] = an + 1; snprintf(txt, sizeof txt, "Body diode %.2f V", vf); }
      else if (onp.cond && !on.cond) { d["kind"] = "pmos"; pins["G"] = g + 1; pins["D"] = an + 1; pins["S"] = ka + 1; snprintf(txt, sizeof txt, "Body diode %.2f V", vf); }
      else { d["kind"] = "diode"; pins["A"] = an + 1; pins["K"] = ka + 1;
             snprintf(txt, sizeof txt, "Vf %.3f V · %s", vf, vf < 0.45 ? "Schottky" : vf < 1.0 ? "silicon" : "LED / zener?"); }
      d["txt"] = txt; tpAllLow();
    }
  } else if (nc == 0) {
    float best = 0; int ba = -1, bb = -1;
    for (int a = 0; a < 3; a++) for (int b = a + 1; b < 3; b++) { float c = capPair(a, b); if (c > best) { best = c; ba = a; bb = b; } }
    if (best > 0) { d["kind"] = "cap"; pins["1"] = ba + 1; pins["2"] = bb + 1;
      if (best >= 1e-6f) snprintf(txt, sizeof txt, "%.2f µF", best * 1e6); else snprintf(txt, sizeof txt, "%.1f nF", best * 1e9); d["txt"] = txt; }
    else { d["kind"] = "none"; d["txt"] = "ZIF मध्ये component नाही / open"; }
  } else { d["kind"] = "bad"; d["txt"] = "ओळख पटली नाही (leaky / faulty?)"; }
  tpAllLow();
  String s; serializeJson(d, s); ws.textAll(s);
}

// ---------------- WebSocket ---------------------------------------
void onWs(AsyncWebSocket*, AsyncWebSocketClient* c, AwsEventType t, void* arg, uint8_t* data, size_t len) {
  if (t == WS_EVT_CONNECT) { lastActivity = millis(); return; }
  if (t != WS_EVT_DATA) return;
  AwsFrameInfo* fi = (AwsFrameInfo*)arg;
  if (!(fi->final && fi->index == 0 && fi->len == len && fi->opcode == WS_TEXT)) return;
  JsonDocument d; if (deserializeJson(d, data, len)) return;
  const char* cmd = d["cmd"] | "";
  lastActivity = millis();
  if (!strcmp(cmd, "mode")) { const char* m = d["m"] | "vdc";
    for (int i = 0; i < 12; i++) if (!strcmp(m, MODE_ID[i])) { if (mode != (Mode)i) { mode = (Mode)i; modeChanged = true; } } }
  else if (!strcmp(cmd, "test")) reqTest = true;
  else if (!strcmp(cmd, "scope")) { if (d["run"].is<bool>()) scopeRun = d["run"]; if (d["dt"].is<int>()) scopeDtUs = constrain((int)d["dt"], 20, 5000); }
  else if (!strcmp(cmd, "ao")) autoOffMin = d["min"] | AUTO_OFF_MIN;
  else if (!strcmp(cmd, "log")) logging = d["on"] | false;
  else if (!strcmp(cmd, "ping")) c->text("{\"t\":\"pong\"}");
}

void sendReading(float v, bool ol) {
  char b[160];
  snprintf(b, sizeof b, "{\"t\":\"m\",\"mode\":\"%s\",\"v\":%.6g,\"ol\":%s,\"vp\":%s,\"rng\":\"%s\"}",
           MODE_ID[mode], isnan(v) ? 0.0 : v, ol ? "true" : "false", gVP ? "true" : "false", gRange.c_str());
  ws.textAll(b);
}
void sendSys() {
  char b[260];
  snprintf(b, sizeof b, "{\"t\":\"sys\",\"bat\":{\"v\":%.3f,\"pct\":%d,\"chg\":%s,\"full\":%s},\"pw\":{\"v\":%.4f,\"i\":%.5f},\"tc\":%s,\"tb\":%s,\"ao\":%d}",
    vbat, vpct, charging ? "true" : "false", full ? "true" : "false", lastV, isnan(lastI) ? 0.0f : lastI,
    isnan(tcTemp) ? "null" : String(tcTemp, 2).c_str(), isnan(tcBoard) ? "null" : String(tcBoard, 2).c_str(), (int)autoOffMin);
  ws.textAll(b);
}
void sendScope() {
  float dt = sampleScope(1000, scopeDtUs);
  float ref = readRef(); if (isnan(ref)) ref = 1.65f;
  String s; s.reserve(8200);
  s += "{\"t\":\"scope\",\"dt\":"; s += String(dt, 2); s += ",\"d\":[";
  for (int i = 0; i < 1000; i++) { if (i) s += ','; s += String((ref + (sbuf[i] / 1000.0f - ref) * DIV_GAIN) * V_CAL, 3); }
  s += "]}";
  ws.textAll(s);
}

// ---------------- LCD ---------------------------------------------
void lcdShow(float v, bool ol, const char* unit) {
  if (!hasLCD) return;
  char l1[17], l2[17];
  if (gVP && (mode == M_OHM || mode == M_CONT || mode == M_DIODE || mode == M_CAP)) snprintf(l1, 17, "%-6s VOLTAGE!", MODE_LCD[mode]);
  else if (ol) snprintf(l1, 17, "%-6s       OL", MODE_LCD[mode]);
  else snprintf(l1, 17, "%-6s%8.4g%s", MODE_LCD[mode], v, unit);
  snprintf(l2, 17, "Bat%3d%%%s  WiFi:%d", vpct, charging ? "+" : " ", (int)ws.count());
  lcd.setCursor(0, 0); lcd.print(l1); for (int i = strlen(l1); i < 16; i++) lcd.print(' ');
  lcd.setCursor(0, 1); lcd.print(l2); for (int i = strlen(l2); i < 16; i++) lcd.print(' ');
}

// ---------------- power off ---------------------------------------
void goSleep(const char* why) {
  if (hasLCD) { lcd.clear(); lcd.print("Power off"); lcd.setCursor(0, 1); lcd.print(why); }
  beep(60); delay(80); beep(60);
  k1(false); rangesOff(); tpAllLow(); led(0, 0, 0);
  delay(800);
  if (hasLCD) { lcd.noBacklight(); lcd.noDisplay(); }
  WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF);
  esp_deep_sleep_start();                 // EN button = reset = power on
}

// ==================================================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_K1, OUTPUT); k1(false); rangesOff();
  pinMode(PIN_BUZ, OUTPUT); digitalWrite(PIN_BUZ, LOW);
  pinMode(PIN_TC_CS, OUTPUT); digitalWrite(PIN_TC_CS, HIGH); pinMode(PIN_TC_SCK, OUTPUT); pinMode(PIN_TC_SO, INPUT);
  pinMode(PIN_FREQ, INPUT);
  for (int i = 0; i < 3; i++) tp(i, TZ);
  analogReadResolution(12); analogSetAttenuation(ADC_11db);
  led(0, 0, 20);

  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  hasADS = ads.begin(ADS_ADDR); if (hasADS) { ads.setGain(GAIN_ONE); ads.setDataRate(RATE_ADS1115_475SPS); }
  hasINA = i2cPresent(INA_ADDR); if (hasINA) inaWrite(0x00, 0x4527);   // AVG16, 1.1ms, continuous
  hasLCD = i2cPresent(LCD_ADDR); if (hasLCD) { lcd.init(); lcd.backlight(); lcd.print("ColorCast Meter"); lcd.setCursor(0, 1); lcd.print(hasADS ? "Starting..." : "ADS1115 missing!"); }
  Serial.printf("ADS:%d INA:%d LCD:%d\n", hasADS, hasINA, hasLCD);

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1), IPAddress(255,255,255,0));
  WiFi.softAP(AP_SSID, strlen(AP_PASS) >= 8 ? AP_PASS : nullptr);
  WiFi.setSleep(false);                  // low latency

  ws.onEvent(onWs); server.addHandler(&ws);
  server.on("/id", HTTP_GET, [](AsyncWebServerRequest* r) { r->send(200, "text/plain", METER_ID); });
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) {
    AsyncWebServerResponse* res = r->beginResponse(200, "text/html", INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
    res->addHeader("Content-Encoding", "gzip"); r->send(res); });
  server.onNotFound([](AsyncWebServerRequest* r) { r->send(404, "text/plain", "not found"); });
  server.begin();

  updateBattery();
  beep(40); led(0, 20, 0);
  lastActivity = millis();
}

// ==================================================================
uint32_t tSys = 0, tRead = 0, tScope = 0;
void loop() {
  ws.cleanupClients();
  uint32_t now = millis();

  if (modeChanged) {
    modeChanged = false; k1(false); rangesOff(); tpAllLow(); gRange = "Auto"; gVP = false;
    digitalWrite(PIN_BUZ, LOW); lastActivity = now;
  }

  // ---- system info 1 Hz ----
  if (now - tSys >= 1000) {
    tSys = now; updateBattery(); readTemp();
    if (mode != M_ADC && mode != M_PWR) lastI = readCurrent();
    sendSys();
    if (vbat < VBAT_CUTOFF && vbat > 2.0f) goSleep("Battery low");
    bool idle = ws.count() == 0 && !logging && autoOffMin > 0 && now - lastActivity > (uint32_t)autoOffMin * 60000UL;
    if (idle) goSleep("Auto off");
    // status LED: green ok, blue = phone connected, red = voltage alert, amber = low bat
    if (gVP) led(30, 0, 0); else if (vpct < 15) led(25, 12, 0); else if (ws.count()) led(0, 0, 25); else led(0, 20, 0);
  }

  if (reqTest && mode == M_TESTER) { reqTest = false; runTester(); }
  else reqTest = false;

  // ---- scope frames ----
  if (mode == M_SCOPE) {
    if (scopeRun && now - tScope >= 150 && ws.count()) { tScope = now; sendScope(); }
    return;
  }
  if (mode == M_TESTER) return;

  // ---- main reading ~4 Hz ----
  if (now - tRead < 250) return;
  tRead = now;
  float v = NAN; bool ol = false; const char* unit = "";

  switch (mode) {
    case M_VDC:  k1(false); v = probeVoltage(); ol = fabsf(v) > 30.5f; unit = "V"; gRange = "±30 V"; lastV = v; break;
    case M_VAC:  k1(false); v = measureACrms(); ol = v > 21.5f; unit = "V"; gRange = "True RMS"; break;
    case M_ADC:  v = readCurrent(); lastI = v; ol = fabsf(v) > 10.5f; unit = "A"; gRange = "10 A"; break;
    case M_PWR:  k1(false); lastV = probeVoltage(); lastI = readCurrent(); v = lastV * lastI; unit = "W"; gRange = "V×A"; break;
    case M_HZ:   k1(false); v = measureFreq(); unit = "Hz"; gRange = "74HC14"; break;
    case M_TEMP: readTemp(); v = tcTemp; ol = isnan(tcTemp); unit = "C"; gRange = "K-type"; break;
    case M_OHM: case M_CONT: case M_DIODE: case M_CAP: {
      k1(false); gVP = voltagePresent();
      if (gVP) { k1(false); v = 0; ol = false; digitalWrite(PIN_BUZ, LOW); break; }
      k1(true); delay(2);
      if (mode == M_OHM)  { v = measureOhm(&ol); unit = "R"; }
      if (mode == M_CONT) { float vo; v = ohmAt(1, &vo); ol = v > 200 || isinf(v); gRange = "1k";
                            digitalWrite(PIN_BUZ, (!ol && v < CONT_OHM) ? HIGH : LOW); unit = "R"; }
      if (mode == M_DIODE){ float vo; ohmAt(1, &vo); v = vo; ol = vo > 2.95f; gRange = "~2.6 mA"; unit = "V";
                            if (!ol && vo < 0.05f) beep(30); }
      if (mode == M_CAP)  { v = measureCap(&ol); unit = "F"; }
      if (mode != M_CONT) rangesOff();
      break; }
    default: break;
  }
  if (mode != M_CONT) digitalWrite(PIN_BUZ, LOW);
  gVal = v; gOL = ol;
  sendReading(v, ol);
  lcdShow(v, ol, unit);
}
