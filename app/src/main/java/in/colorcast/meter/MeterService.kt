package `in`.colorcast.meter

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.net.ConnectivityManager
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.PowerManager
import androidx.core.app.NotificationCompat
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread

/**
 * Background मध्ये चालणारी service.
 * Phone "ColorCast-Meter" WiFi ला जोडला गेला की meter ला ping करते,
 * meter सापडला की screen ON करून dashboard उघडते.
 */
class MeterService : Service() {

    companion object {
        const val METER_IP = "192.168.4.1"
        const val METER_ID = "ColorCast-Meter"
        private const val CH_STATUS = "status"
        private const val CH_ALERT = "meter_found"
        private const val N_STATUS = 1
        private const val N_ALERT = 2

        @Volatile var meterNetwork: Network? = null
        @Volatile var activityVisible = false

        fun start(ctx: Context) {
            val i = Intent(ctx, MeterService::class.java)
            if (Build.VERSION.SDK_INT >= 26) ctx.startForegroundService(i) else ctx.startService(i)
        }
    }

    private lateinit var cm: ConnectivityManager
    private val main = Handler(Looper.getMainLooper())
    private var callback: ConnectivityManager.NetworkCallback? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        cm = getSystemService(ConnectivityManager::class.java)
        makeChannels()
        val n = statusNotification("Meter शोधत आहे…")
        if (Build.VERSION.SDK_INT >= 29) {
            startForeground(N_STATUS, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        } else {
            startForeground(N_STATUS, n)
        }
        watchWifi()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int = START_STICKY

    override fun onDestroy() {
        callback?.let { runCatching { cm.unregisterNetworkCallback(it) } }
        super.onDestroy()
    }

    /** WiFi network आला/गेला ते system कडून कळते (polling नाही, battery वाचते) */
    private fun watchWifi() {
        val req = NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET) // meter च्या WiFi ला internet नसते
            .build()
        val cb = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) { probe(network, 0) }
            override fun onLost(network: Network) {
                if (network == meterNetwork) {
                    meterNetwork = null
                    cm.bindProcessToNetwork(null)
                    updateStatus("Meter बंद / दूर आहे")
                }
            }
        }
        callback = cb
        cm.registerNetworkCallback(req, cb)
    }

    /** http://192.168.4.1/id ने "ColorCast-Meter" परत दिले तरच तो आपला meter */
    private fun probe(network: Network, attempt: Int) {
        thread {
            val ok = runCatching {
                val c = network.openConnection(URL("http://$METER_IP/id")) as HttpURLConnection
                c.connectTimeout = 1500; c.readTimeout = 1500
                val body = c.inputStream.bufferedReader().use { it.readText() }
                c.disconnect()
                body.contains(METER_ID)
            }.getOrDefault(false)

            if (ok) main.post { onMeterFound(network) }
            else if (attempt < 15) main.postDelayed({ probe(network, attempt + 1) }, 2000) // ESP32 server उशिरा सुरू झाला तरी
        }
    }

    private fun onMeterFound(network: Network) {
        meterNetwork = network
        // या app चे सगळे traffic (WebView सकट) meter च्या WiFi वरून — mobile data वरून नाही
        cm.bindProcessToNetwork(network)
        updateStatus("Meter जोडलेला ✓")
        if (!activityVisible) openDashboard()
    }

    @Suppress("DEPRECATION")
    private fun openDashboard() {
        // 1) screen ON
        val pm = getSystemService(PowerManager::class.java)
        runCatching {
            pm.newWakeLock(
                PowerManager.SCREEN_BRIGHT_WAKE_LOCK or PowerManager.ACQUIRE_CAUSES_WAKEUP or PowerManager.ON_AFTER_RELEASE,
                "ColorCastMeter:wake"
            ).acquire(5000)
        }
        val open = Intent(this, MainActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP)
        // 2) थेट उघडण्याचा प्रयत्न ("Display over other apps" परवानगी असेल तर चालते)
        runCatching { startActivity(open) }
        // 3) full-screen notification — lock screen / screen off असताना Android स्वतः activity उघडतो
        val pi = PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        val n = NotificationCompat.Builder(this, CH_ALERT)
            .setSmallIcon(android.R.drawable.stat_notify_sync)
            .setContentTitle("ColorCast Meter चालू झाला")
            .setContentText("Dashboard उघडत आहे")
            .setPriority(NotificationCompat.PRIORITY_MAX)
            .setCategory(NotificationCompat.CATEGORY_CALL)
            .setFullScreenIntent(pi, true)
            .setContentIntent(pi)
            .setAutoCancel(true)
            .setTimeoutAfter(10000)
            .build()
        getSystemService(NotificationManager::class.java).notify(N_ALERT, n)
    }

    private fun makeChannels() {
        if (Build.VERSION.SDK_INT < 26) return
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(CH_STATUS, "Meter status", NotificationManager.IMPORTANCE_MIN))
        nm.createNotificationChannel(NotificationChannel(CH_ALERT, "Meter चालू झाल्यावर उघड", NotificationManager.IMPORTANCE_HIGH))
    }

    private fun statusNotification(text: String): Notification {
        val pi = PendingIntent.getActivity(
            this, 1, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        return NotificationCompat.Builder(this, CH_STATUS)
            .setSmallIcon(android.R.drawable.stat_notify_sync_noanim)
            .setContentTitle("ColorCast Meter")
            .setContentText(text)
            .setOngoing(true)
            .setContentIntent(pi)
            .setPriority(NotificationCompat.PRIORITY_MIN)
            .build()
    }

    private fun updateStatus(text: String) {
        getSystemService(NotificationManager::class.java).notify(N_STATUS, statusNotification(text))
    }
}
