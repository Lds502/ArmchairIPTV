package app.armchair.tv

import androidx.media3.common.AudioAttributes
import androidx.media3.common.C

/** What a player does once the app is off the screen. */
enum class Leaving { PAUSE, MUTE, STOP }

/** A film pauses and a live channel lets go of its connection, unless a recording copies what this player downloads: a paused player stops downloading.
 *  With rewind on ([shift]) the recording reads the rewind parts, which do not need the player. */
fun leaving(vod: Boolean, recorded: Boolean, shift: Boolean): Leaving = when {
    vod -> Leaving.PAUSE
    recorded && !shift -> Leaving.MUTE
    else -> Leaving.STOP
}

/** Every player's sound: it takes turns with other apps' (see [androidx.media3.common.Player.setAudioAttributes]). */
val PLAYER_AUDIO: AudioAttributes = AudioAttributes.Builder().setUsage(C.USAGE_MEDIA).setContentType(C.AUDIO_CONTENT_TYPE_MOVIE).build()
