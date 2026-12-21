package `in`.colorcast.meter

import android.annotation.SuppressLint
import android.app.Activity
import android.app.AlertDialog
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Environment
import android.os.PowerManager
import android.print.PrintAttributes
import android.print.PrintManager
import android.provider.MediaStore
import android.provider.Settings
import android.speech.tts.TextToSpeech
import android.view.View
import android.view.WindowManager
import android.Manifest
import android.content.pm.PackageManager
import android.webkit.PermissionRequest
import android.webkit.JavascriptInterface
import android.webkit.WebChromeClient
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.Toast
import java.io.File
import java.util.Locale

class MainActivity : Activity() {

    private lateinit var web: WebView
    private var tts: TextToSpeech? = null
    private var lastBack = 0L
    private var pendingCam: PermissionRequest? = null
    @Volatile private var ttsReady = false
    @Volatile private var vName = ""
    @Volatile private var vRate = 1f
    @Volatile private var vPitch = 1f

    /** निवडलेला voice / speed / pitch लागू कर (TTS तयार झाल्यावर) */
    private fun applyVoice() {
        val t = tts ?: return
        if (!ttsReady) return
        val v = runCatching { t.voices?.firstOrNull { it.name == vName } }.getOrNull()
        if (v != null) t.voice = v else t.language = Locale("en", "IN")
        t.setSpeechRate(vRate)
        t.setPitch(vPitch)
    }

    @SuppressLint("SetJavaScriptEnabled")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (Build.VERSION.SDK_INT >= 27) {
            setShowWhenLocked(true); setTurnScreenOn(true)
        } else {
            @Suppress("DEPRECATION")
            window.addFlags(WindowManager.LayoutParams.FLAG_SHOW_WHEN_LOCKED or WindowManager.LayoutParams.FLAG_TURN_SCREEN_ON)
        }

        web = WebView(this)
        setContentView(web)
        web.setBackgroundColor(0xFF0B0E13.toInt())
        with(web.settings) {
            javaScriptEnabled = true
            domStorageEnabled = true
            allowFileAccess = true
            mediaPlaybackRequiresUserGesture = false
            mixedContentMode = android.webkit.WebSettings.MIXED_CONTENT_ALWAYS_ALLOW
        }
        web.webViewClient = WebViewClient()
        web.webChromeClient = object : WebChromeClient() {
            // Microscope: tablet / USB camera साठी परवानगी
            override fun onPermissionRequest(request: PermissionRequest) {
                runOnUiThread {
                    if (checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) {
                        request.grant(request.resources)
                    } else {
                        pendingCam = request
                        requestPermissions(arrayOf(Manifest.permission.CAMERA), 41)
                    }
                }
            }
        }
        web.addJavascriptInterface(Bridge(), "MeterApp")
        WebView.setWebContentsDebuggingEnabled(true)
        web.loadUrl("file:///android_asset/index.html")

        tts = TextToSpeech(this) { st ->
            if (st == TextToSpeech.SUCCESS) { ttsReady = true; applyVoice() }
        }

        MeterService.start(this)
        askOnce()
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == 41) {
            val r = pendingCam; pendingCam = null
            if (grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) r?.grant(r.resources) else r?.deny()
        }
    }

    override fun onResume() {
        super.onResume()
        MeterService.activityVisible = true
        hideBars()
    }

    override fun onPause() {
        MeterService.activityVisible = false
        super.onPause()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideBars()
    }

    override fun onDestroy() {
        tts?.shutdown()
        web.destroy()
        super.onDestroy()
    }

    @Suppress("DEPRECATION")
    private fun hideBars() {
        window.decorView.systemUiVisibility = (View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                or View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                or View.SYSTEM_UI_FLAG_LAYOUT_STABLE or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION)
    }

    /** Back दोनदा दाबला की menu — Home app बदलणे / phone settings (launcher mode मधून बाहेर पडायला) */
    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        val now = System.currentTimeMillis()
        if (now - lastBack > 1500) { lastBack = now; Toast.makeText(this, "Menu साठी परत Back दाबा", Toast.LENGTH_SHORT).show(); return }
        AlertDialog.Builder(this)
            .setTitle("ColorCast Meter")
            .setItems(arrayOf("Home app बदला (normal phone)", "WiFi settings", "Phone settings", "Dashboard reload", "बंद करा")) { _, w ->
                when (w) {
                    0 -> startActivity(Intent(Settings.ACTION_HOME_SETTINGS))
                    1 -> startActivity(Intent(Settings.ACTION_WIFI_SETTINGS))
                    2 -> startActivity(Intent(Settings.ACTION_SETTINGS))
                    3 -> web.reload()
                    4 -> moveTaskToBack(true)
                }
            }.show()
    }

    /** पहिल्यांदा: battery optimization बंद करायला सांग (नाहीतर itel background service मारतो) */
    @SuppressLint("BatteryLife")
    private fun askOnce() {
        val prefs = getSharedPreferences("meter", Context.MODE_PRIVATE)
        if (prefs.getBoolean("asked", false)) return
        prefs.edit().putBoolean("asked", true).apply()
        val pm = getSystemService(PowerManager::class.java)
        AlertDialog.Builder(this)
            .setTitle("एकदाच setup")
            .setMessage("Meter चालू केल्यावर dashboard आपोआप उघडावा म्हणून:\n\n1) Battery optimization: 'Allow / Don't optimize'\n2) 'Display over other apps': ON\n3) WiFi 'ColorCast-Meter' save करा, 'No internet' विचारले तर 'Stay connected / Always'")
            .setPositiveButton("ठीक") { _, _ ->
                if (!pm.isIgnoringBatteryOptimizations(packageName)) runCatching {
                    startActivity(Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.parse("package:$packageName")))
                }
                if (Build.VERSION.SDK_INT >= 23 && !Settings.canDrawOverlays(this)) runCatching {
                    startActivity(Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.parse("package:$packageName")))
                }
            }.show()
    }

    /** Dashboard (JavaScript) मधून बोलवायच्या functions: window.MeterApp.xxx() */
    inner class Bridge {
        @JavascriptInterface
        fun linked(on: Boolean) = runOnUiThread {
            // meter जोडलेला असेपर्यंत screen बंद होऊ नये
            if (on) window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
            else window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        }

        @JavascriptInterface
        fun charging(on: Boolean) { /* dashboard स्वतः warning दाखवतो */ }

        @JavascriptInterface
        fun speak(text: String) { tts?.speak(text, TextToSpeech.QUEUE_FLUSH, null, "r") }

        /** Phone मधले सगळे TTS voices: [{name, lang, net}] */
        @JavascriptInterface
        fun voices(): String {
            val arr = org.json.JSONArray()
            if (!ttsReady) return arr.toString()
            runCatching {
                tts?.voices?.forEach { v ->
                    if (v.features?.contains(TextToSpeech.Engine.KEY_FEATURE_NOT_INSTALLED) == true) return@forEach
                    arr.put(org.json.JSONObject()
                        .put("name", v.name)
                        .put("lang", v.locale.toLanguageTag())
                        .put("net", v.isNetworkConnectionRequired))
                }
            }
            return arr.toString()
        }

        @JavascriptInterface
        fun setVoice(name: String, rate: Float, pitch: Float) {
            vName = name; vRate = rate; vPitch = pitch
            applyVoice()
        }

        @JavascriptInterface
        fun printPage() = runOnUiThread {
            val pm = getSystemService(PrintManager::class.java)
            pm.print("ColorCast_Report", web.createPrintDocumentAdapter("ColorCast_Report"),
                PrintAttributes.Builder().setMediaSize(PrintAttributes.MediaSize.ISO_A4).build())
        }

        /** Microscope photo (JPEG base64) → Pictures/ColorCastMeter */
        @JavascriptInterface
        fun saveImage(name: String, b64: String) {
            val ok = runCatching {
                val bytes = android.util.Base64.decode(b64, android.util.Base64.DEFAULT)
                if (Build.VERSION.SDK_INT >= 29) {
                    val v = ContentValues().apply {
                        put(MediaStore.Images.Media.DISPLAY_NAME, name)
                        put(MediaStore.Images.Media.MIME_TYPE, "image/jpeg")
                        put(MediaStore.Images.Media.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/ColorCastMeter")
                    }
                    val uri = contentResolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, v)!!
                    contentResolver.openOutputStream(uri)!!.use { it.write(bytes) }
                } else {
                    File(getExternalFilesDir(Environment.DIRECTORY_PICTURES), name).writeBytes(bytes)
                }
            }.isSuccess
            runOnUiThread {
                Toast.makeText(this@MainActivity,
                    if (ok) "Photo saved: Pictures/ColorCastMeter" else "Photo save failed", Toast.LENGTH_SHORT).show()
            }
        }

        @JavascriptInterface
        fun saveFile(name: String, text: String) {
            val ok = runCatching {
                if (Build.VERSION.SDK_INT >= 29) {
                    val v = ContentValues().apply {
                        put(MediaStore.Downloads.DISPLAY_NAME, name)
                        put(MediaStore.Downloads.MIME_TYPE, "text/csv")
                        put(MediaStore.Downloads.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/ColorCastMeter")
                    }
                    val uri = contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, v)!!
                    contentResolver.openOutputStream(uri)!!.use { it.write(text.toByteArray()) }
                } else {
                    File(getExternalFilesDir(null), name).writeText(text)
                }
            }.isSuccess
            runOnUiThread {
                Toast.makeText(this@MainActivity,
                    if (ok) "Saved: Download/ColorCastMeter/$name" else "Save failed", Toast.LENGTH_LONG).show()
            }
        }
    }
}
