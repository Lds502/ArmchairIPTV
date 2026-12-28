package app.armchair.tv

import android.app.Activity
import android.util.Log
import java.io.File

/**
 * Debug mode: the notes that only help to find out what went wrong (which screen rate was asked for, which address was opened, why the icon
 * changed). They are off in normal use, so they cost nothing and leave logcat quiet. Warnings and errors are not affected.
 *
 * Turn it on, either way:
 *   adb shell am start -n app.armchair.tv/.MainActivity --ez debug true         (this start only)
 *   adb shell touch /sdcard/Android/data/app.armchair.tv/files/debug            (every start, until the file is deleted)
 * then read the notes with:  adb logcat -s armchair ArmchairIcon
 */
object Dbg {
    @Volatile var on = false
        private set

    fun init(a: Activity) {
        on = try {
            a.intent?.getBooleanExtra("debug", false) == true || File(a.getExternalFilesDir(null), "debug").exists()
        } catch (_: Exception) { false }
    }

    inline fun d(tag: String, msg: () -> String) { if (on) Log.d(tag, msg()) }
    inline fun i(tag: String, msg: () -> String) { if (on) Log.i(tag, msg()) }
}
