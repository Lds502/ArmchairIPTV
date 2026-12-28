package app.armchair.tv

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.PowerManager
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat

/** Runs while anything is being recorded, so the system keeps the app going when it is left. The recording itself is [Recorder]'s. */
class RecordService : Service() {
    private val wake by lazy { (getSystemService(POWER_SERVICE) as PowerManager).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "armchair:recording") }

    override fun onBind(intent: Intent?) = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        try { ServiceCompat.startForeground(this, 1, notification(intent?.getStringExtra("names").orEmpty()), if (Build.VERSION.SDK_INT >= 29) ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC else 0) }
        catch (e: Exception) { Log.w("Rec", "foreground: ${e.message}") }      // Android 12 and newer refuse it once the app has been left
        if (!wake.isHeld) wake.acquire()
        return START_NOT_STICKY
    }

    override fun onDestroy() { if (wake.isHeld) wake.release(); super.onDestroy() }

    private fun notification(names: String): Notification {
        if (Build.VERSION.SDK_INT >= 26) (getSystemService(NOTIFICATION_SERVICE) as NotificationManager)
            .createNotificationChannel(NotificationChannel("recording", "Recording", NotificationManager.IMPORTANCE_LOW))
        val open = packageManager.getLaunchIntentForPackage(packageName)?.let { PendingIntent.getActivity(this, 0, it, PendingIntent.FLAG_IMMUTABLE) }
        return NotificationCompat.Builder(this, "recording").setSmallIcon(android.R.drawable.presence_video_busy).setContentTitle("Recording").setContentText(names)
            .setContentIntent(open).setOngoing(true).build()
    }

    companion object {
        /** Shows [names] as being recorded; ends the service when there are none. */
        fun show(ctx: Context, names: List<String>) {
            val i = Intent(ctx, RecordService::class.java)
            // (startService, not startForegroundService: a recording that ends at once would stop it before it could show its notification, and the system ends the app for that)
            try { if (names.isEmpty()) ctx.stopService(i) else ctx.startService(i.putExtra("names", names.joinToString(", "))) }
            catch (e: Exception) { Log.w("Rec", "service: ${e.message}") }
        }
    }
}
