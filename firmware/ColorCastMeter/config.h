// ===================================================================
//  ColorCast Smart Meter — config.h
//  सगळे pins PCB netlist (parts.py) प्रमाणे. Board बदलला तर इथेच बदला.
// ===================================================================
#pragma once

// ---------- WiFi (ESP32 स्वतःचा hotspot) ----------
#define AP_SSID      "ColorCast-Meter"
#define AP_PASS      "colorcast1"        // किमान 8 अक्षरे. Password नको असेल तर "" ठेवा
#define METER_ID     "ColorCast-Meter"   // Android app हेच /id वर शोधते

// ---------- I2C : ADS1115 (0x48), INA226 (0x40), LCD (0x27) ----------
#define PIN_SDA      21
#define PIN_SCL      22
#define ADS_ADDR     0x48
#define INA_ADDR     0x40
#define LCD_ADDR     0x27
// ADS1115 channels
#define ADS_DIVA     0   // A0 : voltage divider node
#define ADS_OHM      1   // A1 : Ω node
#define ADS_VBAT     2   // A2 : battery / 2
#define ADS_REF      3   // A3 : 1.65 V reference

// ---------- Ω / diode / continuity / capacitance ----------
#define PIN_K1       23  // AQY212 photoMOS LED (HIGH = Ω path ON)
#define PIN_RNG1     4   // R5  1k
#define PIN_RNG2     16  // R6  10k
#define PIN_RNG3     17  // R7  100k
#define PIN_OHMF     39  // VN : OHM node (fast ESP ADC, R17 10k) — capacitance timing
#define PIN_SCOPE    36  // VP : DIVA node (fast ESP ADC, R18 10k) — scope / AC RMS

// ---------- Frequency (74HC14 output) ----------
#define PIN_FREQ     34

// ---------- Component tester (ZIF) ----------
// TP1 = ZIF pins 1,4,7,8,11,14   TP2 = 2,5,10,13   TP3 = 3,6,9,12
static const int TP_470K[3] = {13, 14, 25};
static const int TP_680[3]  = {12, 27, 26};
static const int TP_SENSE[3]= {35, 32, 33};

// ---------- Temperature: MAX31855 (bit-bang SPI) ----------
#define PIN_TC_CS    5
#define PIN_TC_SCK   18
#define PIN_TC_SO    19
// MAX6675 module वापरला असेल तर खालची ओळ uncomment करा
// #define USE_MAX6675

// ---------- Indication ----------
#define PIN_BUZ      15  // S8050 मधून active buzzer (HIGH = beep)
#define PIN_LED      2   // WS2812 data

// ---------- Analog constants (calibration इथे) ----------
#define R1_DIV       1000000.0f  // R1
#define R2_DIV       47000.0f    // R2
#define DIV_GAIN     ((R1_DIV + R2_DIV) / R2_DIV)   // 22.28
#define V_CAL        1.000f      // ओळखीच्या 12V ने तपासून adjust करा
#define V_OFFSET     0.000f
#define AC_CAL       1.000f
#define R_RNG1       1000.0f
#define R_RNG2       10000.0f
#define R_RNG3       100000.0f
#define OHM_LEAD     0.0f        // probes short करून येणारे Ω इथे टाका
#define V_DRIVE      3.30f       // GPIO HIGH voltage (3V3 rail मोजून टाका)
#define SHUNT_OHM    0.005f      // RS1 5 mΩ  (2×10mΩ parallel = 0.005)
#define I_CAL        1.000f
#define VBAT_DIV     2.0f        // R8/R9 100k/100k

// ---------- Limits / behaviour ----------
#define V_PRESENT    0.10f       // Ω modes मध्ये probes वर यापेक्षा जास्त V = alert
#define CONT_OHM     30.0f       // continuity beep threshold
#define AUTO_OFF_MIN 10          // default auto power-off (minutes, 0 = off)
#define VBAT_CUTOFF  3.45f       // AP2112K LDO: 3.45V खाली 3.3V टिकत नाही → sleep
