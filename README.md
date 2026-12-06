# ColorCast Meter: Android app (itel A23 Pro)

Meter चालू केला की phone ची screen ON होते आणि dashboard आपोआप उघडतो.
Data WiFi ने येतो. Phone चा USB port फक्त charging साठी वापरला जातो.

## APK कसा बनवायचा (PC वर Android Studio नसला तरी चालतो)

1. GitHub वर नवीन repository बनव, उदा. `ColorCastMeterApp`.
2. या zip मधल्या सगळ्या files त्या repository मध्ये upload कर. `.github` folder पण upload झाला पाहिजे.
3. Repository मध्ये **Actions** tab उघड, "Build APK" निवड आणि **Run workflow** दाब. Push केल्यावर पण build आपोआप चालतो.
4. साधारण 5 मिनिटांत build पूर्ण होतो. त्या run मध्ये खाली **Artifacts → ColorCastMeter-apk** download कर. त्यात `app-debug.apk` असेल.
5. APK phone वर copy करून install कर. "Unknown sources" ला परवानगी द्यावी लागेल.

Android Studio असेल तर folder Open कर आणि Run ▶ दाब, तेही चालेल.

## Phone चा setup (एकदाच करायचा)

1. Meter चालू कर. Phone च्या WiFi settings मध्ये **ColorCast-Meter** ला connect कर. "No internet" विचारले तर **Stay connected / Always** निवड.
2. App उघड. तो जे विचारेल ते सगळे Allow कर:
   - Battery optimization: **Don't optimize** (नाहीतर itel background service बंद करतो)
   - **Display over other apps**: ON
   - Notifications: ON
3. Phone फक्त meter साठीच वापरणार असशील तर Home बटण दाब आणि **ColorCast Meter** ला **Always** निवड (launcher mode).
   - Normal phone वर परत जायचे असेल तर: Back दोनदा दाब → "Home app बदला".
4. हा phone dashboard साठीच असेल तर Mobile data बंद ठेवलेला बरा.

## रोज वापर

Meter ON करताच phone WiFi ला जोडला जातो. App ला meter सापडतो, screen ON होते आणि dashboard उघडतो.
Meter जोडलेला असेपर्यंत screen ON राहते. Meter बंद केला की screen नेहमीप्रमाणे बंद होते.

## ESP32 firmware ला काय द्यावे लागेल

| URL | काम |
|---|---|
| `http://192.168.4.1/id` | फक्त `ColorCast-Meter` हा text परत द्यायचा (app याच्यावरून meter ओळखते) |
| `ws://192.168.4.1/ws` | WebSocket: readings (JSON format `index.html` मध्ये comment मध्ये लिहिलेला आहे) |
| `http://192.168.4.1/` | `index.html` (browser मधून पण dashboard उघडता यावा म्हणून, optional) |

ESP32 SoftAP: SSID `ColorCast-Meter`. Password ठेवलास तर phone मध्ये एकदा टाकायचा.

## Files

- `app/src/main/assets/index.html`: dashboard (ESP32 वरची file आणि ही एकच ठेवायची)
- `MeterService.kt`: background मध्ये meter शोधते, screen ON करते आणि app उघडते
- `MainActivity.kt`: full-screen dashboard, आवाज (TTS), CSV save, Report PDF print
- `BootReceiver.kt`: phone restart झाला तरी service सुरू होते
