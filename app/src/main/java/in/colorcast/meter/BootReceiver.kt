package `in`.colorcast.meter

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent

/** Phone restart झाला तरी meter शोधणारी service आपोआप सुरू */
class BootReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        MeterService.start(context)
    }
}
