package app.armchair.tv

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import kotlin.math.exp
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin

/** The desktop app's soft spacebar "thock" for moving round the menus: made once, played from memory. */
object UiSound {
    private const val RATE = 44100
    private val LEVEL = mapOf("soft" to 0.05f, "normal" to 0.12f, "loud" to 0.3f)
    private val tracks = HashMap<String, Array<AudioTrack>>()
    private val next = HashMap<String, Int>()
    private var last = 0L

    private fun make(): ShortArray {
        val n = RATE * 45 / 1000
        val rnd = java.util.Random(3)
        val modes = arrayOf(doubleArrayOf(330.0, 0.5, 7.0), doubleArrayOf(560.0, 0.6, 6.0), doubleArrayOf(880.0, 0.45, 5.0), doubleArrayOf(1400.0, 0.25, 3.5))
        val out = DoubleArray(n)
        var lp = 0.0; var smooth = 0.0
        for (i in 0 until n) {
            val t = i.toDouble() / RATE
            lp += 0.16 * ((rnd.nextDouble() * 2 - 1) - lp)
            var v = 1.5 * lp * 4.0 * exp(-t * 1000 / 4.5)
            for (m in modes) v += m[1] * sin(2 * Math.PI * m[0] * t * (1.0 + 0.04 * exp(-t * 90))) * exp(-t * 1000 / m[2])
            v *= min(1.0, t / 0.0006)
            v *= if (i < n - 300) 1.0 else (n - i) / 300.0
            smooth += 0.55 * (v - smooth)
            out[i] = max(-1.0, min(1.0, smooth))
        }
        val peak = out.maxOf { kotlin.math.abs(it) }.let { if (it == 0.0) 1.0 else it }
        return ShortArray(n) { (out[it] / peak * 32767).toInt().toShort() }
    }
    private val base: ShortArray by lazy { make() }

    private fun pool(vol: String): Array<AudioTrack> = tracks.getOrPut(vol) {
        val lv = LEVEL[vol] ?: 0.12f
        val pcm = ShortArray(base.size) { (base[it] * lv).toInt().toShort() }
        Array(4) {
            val t = AudioTrack.Builder()
                .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ASSISTANCE_SONIFICATION).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
                .setAudioFormat(AudioFormat.Builder().setSampleRate(RATE).setEncoding(AudioFormat.ENCODING_PCM_16BIT).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
                .setBufferSizeInBytes(pcm.size * 2).setTransferMode(AudioTrack.MODE_STATIC).build()
            t.write(pcm, 0, pcm.size); t
        }
    }

    // The audio calls (stop, reload, play) talk to the system's audio service and can take several milliseconds each on a small box,
    // so they run on a thread of their own and a key press on the main thread is not held up by them.
    private val worker by lazy { android.os.Handler(android.os.HandlerThread("armchair-click").also { it.start() }.looper) }

    fun click(vol: String) {
        val now = android.os.SystemClock.uptimeMillis()
        if (now - last < 40) return          // a held key is a patter, not a buzz
        last = now
        worker.post {
            try {
                val p = pool(vol); val i = (next[vol] ?: 0) % p.size; next[vol] = i + 1
                p[i].stop(); p[i].reloadStaticData(); p[i].play()
            } catch (_: Exception) {}
        }
    }
}
