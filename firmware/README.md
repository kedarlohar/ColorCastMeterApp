# ColorCast Smart Meter: ESP32 firmware v1

## Upload कसे करायचे (Arduino IDE 2)

1. **Board install करा:** File → Preferences → "Additional boards manager URLs" मध्ये हा URL टाका:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
   मग Boards Manager मध्ये **esp32 by Espressif (3.x)** install करा.
2. **Libraries install करा (Library Manager):**
   - ESP Async WebServer (ESP32Async)
   - Async TCP (ESP32Async)
   - Adafruit ADS1X15 (BusIO पण विचारेल, तीही install करा)
   - ArduinoJson (v7)
   - LiquidCrystal I2C (Frank de Brabander)
3. `ColorCastMeter` folder मधली `ColorCastMeter.ino` उघडा.
4. Board मध्ये **ESP32 Dev Module** निवडा, योग्य COM port निवडा आणि Upload दाबा.
   Upload सुरू होत नसेल तर ESP32 वरचे BOOT बटण दाबून धरा.

## Arduino IDE न वापरता (.bin फाईल)

https://github.com/kedarlohar/ColorCastMeterApp/releases/tag/firmware येथून `ColorCastMeter-firmware-full.bin` download करा.
ती ESP Flash Download Tool किंवा esptool ने **0x0** address वर flash करा.

## Pins (PCB netlist प्रमाणे)

| काम | GPIO |
|---|---|
| I2C SDA / SCL (ADS1115, INA226, LCD) | 21 / 22 |
| K1 photoMOS (Ω path) | 23 |
| Range 1k / 10k / 100k | 4 / 16 / 17 |
| OHM fast ADC / Scope ADC | 39 (VN) / 36 (VP) |
| Frequency (74HC14) | 34 |
| Tester 470k drive | 13 / 14 / 25 |
| Tester 680 drive | 12 / 27 / 26 |
| Tester sense TP1/TP2/TP3 | 35 / 32 / 33 |
| MAX31855 CS / SCK / SO | 5 / 18 / 19 |
| Buzzer (S8050) / WS2812 | 15 / 2 |

ADS1115 चे channels: A0 = divider (DIVA), A1 = Ω node, A2 = battery/2, A3 = 1.65V REF.

## पहिल्यांदा calibration (`config.h` मध्ये)

1. **V_CAL:** एखादा ओळखीचा voltage मोजा, उदा. चांगल्या meter ने मोजलेला 12.00V. Reading 11.90 आली तर `V_CAL = 12.00 / 11.90`.
2. **OHM_LEAD:** दोन्ही probes एकमेकांना short करा. जे Ω दिसतील ते इथे टाका.
3. **V_DRIVE:** 3V3 rail चा खरा voltage मोजून टाका. Ω reading साठी हे महत्त्वाचे आहे.
4. **I_CAL:** ओळखीचा current (उदा. 1A) मोजून ratio टाका.
5. MAX6675 module वापरत असाल तर `#define USE_MAX6675` uncomment करा.

## Serial monitor (115200)

सुरुवातीला `ADS:1 INA:1 LCD:1` असे दिसले पाहिजे. एखादा `0` आला तर त्या module चे wiring किंवा I2C address तपासा.

## Dashboard बदलला तर

`python3 tools/make_index_h.py` चालवा. GitHub वर push केल्यावर हे काम CI पण करते.

## Microscope camera (ESP32-CAM)

`ColorCastMicroscopeCam/ColorCastMicroscopeCam.ino` AI-Thinker ESP32-CAM वर upload करा. Board: **AI Thinker ESP32-CAM**. Upload करताना IO0 GND ला जोडा, नंतर काढा.
ESP32-CAM स्वतःहून meter च्या WiFi ला जोडतो (IP 192.168.4.50). Dashboard मध्ये 🔬 Microscope दाबलं की live view दिसतो.
OV2640 चा मूळ lens काढून projector lens मागे sensor ठेवा. Flash LED चा प्रकाश dashboard मधल्या 💡 slider ने कमी-जास्त करता येतो.
