package app.armchair.tv

import android.content.Context
import android.util.Log
import android.os.SystemClock
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.media3.common.MediaItem
import androidx.media3.common.PlaybackException
import androidx.media3.common.Player
import androidx.media3.exoplayer.video.VideoFrameMetadataListener
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.ui.PlayerView
import kotlinx.coroutines.delay
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import androidx.lifecycle.viewModelScope

/**
 * One channel's playback. Live plays the channel address; going back opens the provider's
 * catch-up at a wall-clock time, so the bar always speaks in wall-clock time. [origin] is the
 * wall time of position 0 of a catch-up stream (0 while live).
 */
private const val TAG = "Armchair"

/** Addresses carry the login; keep it out of the log. */
// (compiled once: a pattern built on every call costs a small box a noticeable part of a frame when a channel opens)
private val RX_LOGIN_PATH = Regex("/(timeshift|live)/[^/]+/[^/]+/")
private val RX_LOGIN_QUERY = Regex("(username|password)=[^&]+")
private val RX_M3U8 = Regex("(/live/[^/]+/[^/]+/[^/.]+)\\.m3u8$")
private fun safe(u: String?): String? =
    u?.replace(RX_LOGIN_PATH, "/$1/***/***/")?.replace(RX_LOGIN_QUERY, "$1=***")

/** Channels whose hardware decoder refused their pictures: they play with the software decoder from then on (until the app closes). */
object Decoders {
    @Volatile var soft = false
    val channels = java.util.Collections.synchronizedSet(HashSet<String>())
}

/** The renderers every player here is built with (also the preview tile's: the full-screen player may carry on with that very player, so it must be the same kind). */
fun armchairRenderers(ctx: Context, m: AppModel): androidx.media3.exoplayer.DefaultRenderersFactory {
    val passthrough = m.ui("passthrough", "off") != "off"
    return object : androidx.media3.exoplayer.DefaultRenderersFactory(ctx) {
        init {
            // How long the video may "join" late. The log showed the sound ready after ~2 s and the first picture several seconds later, so
            // the sound ran over the old frozen picture. Waiting up to 8 s for the picture starts both together. Not 0 (wait for ever).
            setAllowedVideoJoiningTimeMs(8000)
            setEnableDecoderFallback(true)
            setExtensionRendererMode(androidx.media3.exoplayer.DefaultRenderersFactory.EXTENSION_RENDERER_MODE_ON)   // the FFmpeg decoder, where the box has none for a format
            val soft = m.ui("decoder", "auto") == "software"
            // Software first when Settings says so, or for a channel whose hardware decoder failed to decode it (see Decoders)
            setMediaCodecSelector { mime, secure, tunnel ->
                val l = androidx.media3.exoplayer.mediacodec.MediaCodecSelector.DEFAULT.getDecoderInfos(mime, secure, tunnel)
                if (soft || Decoders.soft) l.sortedBy { !it.softwareOnly } else l
            }
        }
        // the FFmpeg audio decoder, added by name from whichever package this build of it uses
        override fun buildAudioRenderers(context: Context, extensionRendererMode: Int, mediaCodecSelector: androidx.media3.exoplayer.mediacodec.MediaCodecSelector,
                                         enableDecoderFallback: Boolean, audioSink: androidx.media3.exoplayer.audio.AudioSink, eventHandler: android.os.Handler,
                                         eventListener: androidx.media3.exoplayer.audio.AudioRendererEventListener, out: ArrayList<androidx.media3.exoplayer.Renderer>) {
            super.buildAudioRenderers(context, extensionRendererMode, mediaCodecSelector, enableDecoderFallback, audioSink, eventHandler, eventListener, out)
            val pkg = Ffmpeg.find(context) ?: return
            val cn = "$pkg.FfmpegAudioRenderer"
            if (out.any { it.javaClass.name == cn }) return
            try {
                val r = Class.forName(cn).getConstructor(android.os.Handler::class.java, androidx.media3.exoplayer.audio.AudioRendererEventListener::class.java, androidx.media3.exoplayer.audio.AudioSink::class.java)
                    .newInstance(eventHandler, eventListener, audioSink) as androidx.media3.exoplayer.Renderer
                // Settings > Audio decoding "Prefer software": FFmpeg goes ahead of the TV's own audio decoder, which stays as the fallback
                val at = if (m.ui("adecoder", "auto") == "software") out.indexOfFirst { it.javaClass.simpleName == "MediaCodecAudioRenderer" } else -1
                if (at >= 0) out.add(at, r) else out += r
            } catch (e: Throwable) { Log.w(TAG, "FFmpeg audio renderer: ${e.javaClass.simpleName} ${e.message}") }
        }
        override fun buildAudioSink(context: Context, enableFloat: Boolean, enableParams: Boolean): androidx.media3.exoplayer.audio.AudioSink? =
            androidx.media3.exoplayer.audio.DefaultAudioSink.Builder(context)
                .setAudioCapabilities(if (passthrough) androidx.media3.exoplayer.audio.AudioCapabilities.getCapabilities(context)
                                      else androidx.media3.exoplayer.audio.AudioCapabilities.DEFAULT_AUDIO_CAPABILITIES)
                .setEnableFloatOutput(enableFloat).setEnableAudioTrackPlaybackParams(enableParams).build()
    }
}

/** Transport-stream reading that accepts recovery points as entry points (catch-up and live streams are cut mid-picture-group). */
fun armchairExtractors() = androidx.media3.extractor.DefaultExtractorsFactory().setTsExtractorFlags(
    androidx.media3.extractor.ts.DefaultTsPayloadReaderFactory.FLAG_ALLOW_NON_IDR_KEYFRAMES or
        androidx.media3.extractor.ts.DefaultTsPayloadReaderFactory.FLAG_DETECT_ACCESS_UNITS)

class Playback(ctx: Context, private val m: AppModel, val channel: Channel) {
    private val appCtx: Context = ctx.applicationContext
    /** A catch-up stream whose picture stalled is read again without counting recovery points as entry points (see the watchdog in start()). */
    private var strict = false
    private val bufMs = m.uiInt("buffer", 15) * 1000
    private val ua = UA_STRINGS[m.ui("ua", "default")].orEmpty()
    private val auth: String? = splitAuth(channel.url).second
    private var released = false
    /** The preview tile's player for this very channel, if one is running: it carries on instead of reconnecting. */
    private val adopted: ExoPlayer? = if (!channel.vod && ua.isEmpty() && m.playAt == 0L && (m.ui("rewind", "off").toIntOrNull() ?: 0) == 0)
        m.livePreview?.takeIf { it.first == channel.id && it.second.playbackState != Player.STATE_IDLE }?.also { m.livePreview = null; m.previewPlayers.remove(it.second) }?.second else null
    private val passthrough = m.ui("passthrough", "off") != "off"
    private val renderers = armchairRenderers(ctx, m)
    private var leveller: android.media.audiofx.LoudnessEnhancer? = null
    /** Volume levelling for this video: the setting to begin with, changed from the Audio tab for this video only. */
    var levelMode by mutableStateOf(m.ui("normalise", "off"))
    private fun applyLevel() {
        val gain = when (levelMode) { "gentle" -> 300; "strong" -> 800; "loudness" -> 550; else -> 0 }
        try { leveller?.release() } catch (_: Exception) {}
        leveller = null
        if (gain <= 0 || passthrough) return
        val id = player.audioSessionId
        if (id == 0) return
        try { leveller = android.media.audiofx.LoudnessEnhancer(id).apply { setTargetGain(gain); enabled = true } }
        catch (e: Exception) { Log.w(TAG, "levelling: ${e.message}") }
    }
    fun cycleLevel() {
        val ids = NORMALISE_OPTS.map { it.first }
        levelMode = ids[(ids.indexOf(levelMode) + 1) % ids.size]
        applyLevel()
    }
    /** Where this player's downloaded bytes can be copied to a recording (a player carried over from the preview already has its own). */
    val tap: RecTap = adopted?.let { m.taps[it] } ?: RecTap()
    private fun wrap(f: androidx.media3.datasource.DataSource.Factory) = if (channel.vod) f else teeFactory(f, tap)
    private val loads: SwitchingLoadControl = adopted?.let { m.loads[it] } ?: SwitchingLoadControl(Th.lowEnd, bufMs, full = true)
    val player: ExoPlayer = adopted ?: ExoPlayer.Builder(ctx, renderers)
        .setLoadControl(loads)
        .apply {
            // Live and catch-up streams are often cut mid-picture-group, and many providers mark their entry points as recovery points
            // rather than full keyframes. Counting those lets the picture start at the first one instead of waiting for the next full keyframe.
            // Films and recordings are read plainly (recovery points as entry points are for live and catch-up streams, and a recording began as one:
            // this box's decoder showed one picture, then stopped while the sound went on)
            val extractors = if (channel.vod) androidx.media3.extractor.DefaultExtractorsFactory() else armchairExtractors()
            if ((ua.isNotEmpty() || auth != null) && !channel.url.startsWith("file:")) setMediaSourceFactory(
                androidx.media3.exoplayer.source.DefaultMediaSourceFactory(
                    wrap(androidx.media3.datasource.DefaultHttpDataSource.Factory().setAllowCrossProtocolRedirects(true)
                        .apply { if (ua.isNotEmpty()) setUserAgent(ua); if (auth != null) setDefaultRequestProperties(mapOf("Authorization" to auth)) }),
                    extractors))
            else setMediaSourceFactory(androidx.media3.exoplayer.source.DefaultMediaSourceFactory(wrap(androidx.media3.datasource.DefaultDataSource.Factory(ctx)), extractors))
        }
        .build()
    init { loads.full = true; m.loads[player] = loads }
    init { if (adopted == null) player.setAudioAttributes(PLAYER_AUDIO, true) }
    init { if (adopted == null) { m.taps[player] = tap; if (!channel.vod) armRing(ctx, m, player, tap) } }
    /** Whether a recording can copy this player's bytes: a live channel read straight from the provider (not a catch-up, a kept window, or a film). */
    fun canTee(): Boolean = !channel.vod && ts == null && origin == 0L && !released && !handed
    /** The rewind copy this screen plays from, when a recording can be made from it. */
    fun shift(): TimeShift? = ts?.takeIf { !channel.vod && origin == 0L && !released && !handed }
    // A jump in a film lands on the nearest keyframe instead of decoding forward from the one before. Left alone for live and catch-up
    // streams: they have no keyframe index to look in, and a jump there is a new request anyway.
    init { if (channel.vod) try { player.setSeekParameters(androidx.media3.exoplayer.SeekParameters.CLOSEST_SYNC) } catch (_: Exception) {} }
    val skipMs: Long = m.uiInt("skip", 10) * 1000L
    val btnMs: Long = m.uiInt("skipbtn", m.uiInt("skip", 10)) * 1000L
    var buffering by mutableStateOf(false)
    /** A catch-up jump just opened: the sound is held back until the picture is really moving (see start()). */
    private var holdForPicture = false
    private var openedAt = 0L
    private var openedFirst = 0L      // for the log: when the picture first appeared after an open
    private var gotPicture = true
    var origin by mutableLongStateOf(0L)
    /** Wall time the user has scrubbed to but not yet jumped to (0 = none). */
    var pending by mutableLongStateOf(0L)
    /** Where a film or recording will jump to when the key is let go (-1: not scrubbing), so the bar glides and the video seeks once. */
    var vpend by mutableLongStateOf(-1L)
    var lastDir by mutableIntStateOf(0)
    var note by mutableStateOf("")
    /** Name of the video decoder in use (for the HW/SW badge and the Info tab). */
    var decoder by mutableStateOf("")
    val decoderIsSoftware: Boolean get() = decoder.isNotEmpty() && decoder.lowercase().let {
        it.startsWith("omx.google.") || it.startsWith("c2.android.") || it.contains("ffmpeg") || it.contains("dav1d") || it.contains("libgav1") || it.endsWith(".sw")
    }
    /** Measured frame rate (for streams that don't declare one), 0 until known. */
    var fps by mutableIntStateOf(0)
    private var fpsT = 0L
    private var fpsN = 0
    /** Bytes the player has loaded, and the measured rate of the whole stream in bits per second (0 until known). */
    var loadedBytes = 0L
    var streamBps by mutableIntStateOf(0)
    private var rateT = 0L
    private var rateBytes = 0L
    private var ratePos = 0L
    private fun sampleRate() {
        if (!player.isPlaying) { rateT = 0; return }
        val now = SystemClock.uptimeMillis(); val pos = player.currentPosition
        if (rateT == 0L || pos < ratePos) { rateT = now; rateBytes = loadedBytes; ratePos = pos; return }
        if (now - rateT >= 8000) {
            val dBytes = loadedBytes - rateBytes; val dPos = pos - ratePos
            if (dPos > 3000 && dBytes > 0) streamBps = (dBytes * 8000L / dPos).toInt()
            rateT = now; rateBytes = loadedBytes; ratePos = pos
        }
    }
    // The frame rate from the pictures themselves: the gap between the times of consecutive frames. Streams that carry no frame rate
    // (most transport streams) leave the track's own figure empty, and counting frames shown is thrown off by a slow start.
    private val framePts = LongArray(48)
    private var frameN = 0
    init {
        try {
            player.setVideoFrameMetadataListener(VideoFrameMetadataListener { pts, _, _, _ ->
                synchronized(framePts) { framePts[frameN % framePts.size] = pts; frameN++ }
            })
        } catch (_: Throwable) {}
    }
    private fun fpsFromFrames(): Int {
        val ts: List<Long> = synchronized(framePts) {
            if (frameN < 24) return 0
            val n = minOf(frameN, framePts.size)
            (frameN - n until frameN).map { framePts[it % framePts.size] }
        }
        val gaps = ts.zipWithNext { a, b -> b - a }.filter { it > 4_000 }.sorted()
        if (gaps.size < 12) return 0
        val rate = 1_000_000.0 / gaps[gaps.size / 2]
        val std = listOf(23.976 to 24, 24.0 to 24, 25.0 to 25, 29.97 to 30, 30.0 to 30, 50.0 to 50, 59.94 to 60, 60.0 to 60)
        return std.minByOrNull { Math.abs(it.first - rate) }?.takeIf { Math.abs(it.first - rate) < it.first * 0.04 }?.second ?: 0
    }
    /** The video view, so a measured frame rate can be handed to its surface (see [matchRate]). */
    @Volatile var view: PlayerView? = null
    private var matchedRate = 0
    // "Match refresh rate" is done by the player from the frame rate the stream states. Streams that state none (most transport
    // streams) are never matched, so the rate measured from the pictures is given to the surface here instead, the same way.
    private fun matchRate(rate: Int) {
        if (rate <= 0 || rate == matchedRate || m.ui("fps", "off") != "on" || android.os.Build.VERSION.SDK_INT < 30) return
        if ((player.videoFormat?.frameRate ?: 0f) > 0f) return          // the player does this itself
        val sv = view?.videoSurfaceView as? android.view.SurfaceView ?: return
        val surface = sv.holder.surface
        if (surface == null || !surface.isValid) return
        try {
            if (android.os.Build.VERSION.SDK_INT >= 31)
                surface.setFrameRate(rate.toFloat(), android.view.Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE, android.view.Surface.CHANGE_FRAME_RATE_ONLY_IF_SEAMLESS)
            else surface.setFrameRate(rate.toFloat(), android.view.Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE)
            matchedRate = rate
            Dbg.i("armchair") { "refresh rate: asked the screen for $rate Hz (measured from the pictures)" }
        } catch (e: Throwable) { Log.w("armchair", "refresh rate: could not ask for $rate Hz: $e") }
    }
    fun sampleFps() {
        sampleRate()
        if (fps == 0) fpsFromFrames().let { if (it > 0) fps = it }
        if (fps > 0) matchRate(fps)
        try {
            if (!player.isPlaying) { fpsT = 0; return }
            val c = player.videoDecoderCounters ?: return
            c.ensureUpdated()
            val now = SystemClock.uptimeMillis(); val n = c.renderedOutputBufferCount
            if (fpsT == 0L || n < fpsN) { fpsT = now; fpsN = n; return }
            if (now - fpsT >= 3000) {
                val r = (n - fpsN) * 1000f / (now - fpsT)
                val snap = listOf(24, 25, 30, 50, 60).minByOrNull { Math.abs(it - r) }!!
                if (Math.abs(snap - r) < 2f) fps = snap
                fpsT = now; fpsN = n
            }
        } catch (_: Exception) {}
    }
    var paused by mutableStateOf(false)
    /** Ticks four times a second so the bar redraws. */
    var tick by mutableLongStateOf(System.currentTimeMillis())
    private var pausedAt = 0L
    private var cands: List<String> = emptyList()
    private var ci = 0

    val canRewind: Boolean
        get() = channel.archiveDays > 0 && channel.streamId != null && m.currentLogin?.kind == "xtream"
    private val archiveMs: Long get() = channel.archiveDays * 86_400_000L

    private lateinit var listener: Player.Listener
    init {
        player.videoChangeFrameRateStrategy = if (m.ui("fps", "off") == "on")
            androidx.media3.common.C.VIDEO_CHANGE_FRAME_RATE_STRATEGY_ONLY_IF_SEAMLESS else androidx.media3.common.C.VIDEO_CHANGE_FRAME_RATE_STRATEGY_OFF
        val al = m.ui("alang", "")
        val subsOn = m.ui("subs", "on") == "on" && m.ui("slang", "") != "off"
        val sls = listOf(m.ui("slang", ""), m.ui("slang2", "")).filter { it.isNotEmpty() && it != "off" }
        player.trackSelectionParameters = player.trackSelectionParameters.buildUpon().apply {
            clearVideoSizeConstraints()      // a player carried over from the preview tile was capped to a small picture
            if (al.isNotEmpty()) setPreferredAudioLanguage(al)
            if (m.ui("surround", "off") == "on") setMaxAudioChannelCount(Int.MAX_VALUE)
            if (subsOn) { if (sls.isNotEmpty()) setPreferredTextLanguages(*sls.toTypedArray()); setIgnoredTextSelectionFlags(0) }
            else setIgnoredTextSelectionFlags(androidx.media3.common.C.SELECTION_FLAG_DEFAULT or androidx.media3.common.C.SELECTION_FLAG_FORCED)
        }.build()
        // Volume levelling: a gain on the audio session (Android has no compressor everywhere, so this lifts quiet programmes)
        applyLevel()
        player.addListener(object : Player.Listener { override fun onAudioSessionIdChanged(audioSessionId: Int) { applyLevel() } })
        listener = object : Player.Listener {
            override fun onPlayerError(error: PlaybackException) {
                (error.cause as? androidx.media3.datasource.HttpDataSource.InvalidResponseCodeException)?.responseCode?.let { if (it == 460 || it == 429) refusedCode = it }
                Log.w(TAG, "error ${error.errorCodeName} on ${safe(cands.getOrNull(ci))}")
                val dropped = error.errorCode in listOf(PlaybackException.ERROR_CODE_IO_NETWORK_CONNECTION_FAILED, PlaybackException.ERROR_CODE_IO_NETWORK_CONNECTION_TIMEOUT,
                    PlaybackException.ERROR_CODE_IO_UNSPECIFIED, PlaybackException.ERROR_CODE_BEHIND_LIVE_WINDOW, PlaybackException.ERROR_CODE_TIMEOUT)
                if (error.errorCode == PlaybackException.ERROR_CODE_DECODING_FAILED && !Decoders.soft && m.ui("decoder", "auto") != "software" && !released) {
                    // the phone's hardware decoder choked on this stream: use the software one for it
                    Decoders.soft = true; Decoders.channels += channel.id; note = "Switching to software decoding…"
                    Log.w(TAG, "hardware decoder failed on ${channel.name}; trying software")
                    start()
                } else if (!channel.vod && origin == 0L && dropped && m.ui("reconnect", "on") == "on" && reconnects < 6 && SystemClock.uptimeMillis() - lastReconnect > 2000) {
                    reconnects++; lastReconnect = SystemClock.uptimeMillis(); note = "Reconnecting…"; start()
                } else if (!channel.vod && origin == 0L && !released && quickRetries < 2 && ci + 1 >= cands.size) {
                    // a provider can refuse a stream for a moment (connection slot still held, a hiccup): stopping and playing again works, so do that
                    quickRetries++; lastErr = error.errorCodeName.removePrefix("ERROR_CODE_"); note = "Retrying…"
                    val o = ++retryToken
                    m.viewModelScope.launch { delay(1200); if (!released && retryToken == o) start() }
                } else { lastErr = error.errorCodeName.removePrefix("ERROR_CODE_"); nextCandidate() }
            }
            override fun onPlayWhenReadyChanged(playWhenReady: Boolean, reason: Int) {
                if (!playWhenReady && reason == Player.PLAY_WHEN_READY_CHANGE_REASON_AUDIO_FOCUS_LOSS) { paused = true; pausedAt = if (origin == 0L) System.currentTimeMillis() else 0L }
            }
            override fun onPlaybackStateChanged(state: Int) {
                buffering = state == Player.STATE_BUFFERING || holdForPicture
                if (state == Player.STATE_READY) quickRetries = 0
                if (state == Player.STATE_READY) openedAt = 0
                if (state == Player.STATE_ENDED) onEnded()
            }
        }
        Ffmpeg.find(ctx); Dbg.i(TAG) { "FFmpeg audio decoder: " + Ffmpeg.state() }
        player.addListener(listener)
        player.addAnalyticsListener(object : androidx.media3.exoplayer.analytics.AnalyticsListener {
            override fun onVideoDecoderInitialized(eventTime: androidx.media3.exoplayer.analytics.AnalyticsListener.EventTime, decoderName: String,
                                                   initializedTimestampMs: Long, initializationDurationMs: Long) { decoder = decoderName }
            override fun onRenderedFirstFrame(eventTime: androidx.media3.exoplayer.analytics.AnalyticsListener.EventTime, output: Any, renderTimeMs: Long) {
                gotPicture = true
            }
            override fun onLoadCompleted(eventTime: androidx.media3.exoplayer.analytics.AnalyticsListener.EventTime, loadEventInfo: androidx.media3.exoplayer.source.LoadEventInfo,
                                         mediaLoadData: androidx.media3.exoplayer.source.MediaLoadData) { loadedBytes += loadEventInfo.bytesLoaded }
        })
        val at = m.playAt; m.playAt = 0L
        if (adopted != null && m.previewCatchup) { origin = m.previewOrigin; m.previewCatchup = false }      // the tile was showing a catch-up programme: carry on in it
        if (adopted != null) { adopted.volume = 1f; adopted.playWhenReady = true; cands = listOf(splitAuth(liveUrl()).first); ci = 0; paused = false; buffering = adopted.playbackState == Player.STATE_BUFFERING }
        else if (at > 0 && canRewind) openCatchup(at) else goLive()
    }

    /** The picture was already playing in the preview tile, so it is there at once (no connecting first). */
    val wasAdopted: Boolean get() = adopted != null
    private var handed = false
    private var reopening = false
    val isReleased: Boolean get() = released
    /** Whether Back can hand this channel to the preview tile (it is live, playing, and the preview is on). */
    fun canHandOver(): Boolean = !released && !handed && ts == null && !channel.vod && !paused && player.playbackState == Player.STATE_READY &&
        m.ui("preview", m.previewDefault) == "on" && !m.settingsOpen
    /** Back to the guide: gives this live channel to the preview tile now (the same player, no new connection) while this object's picture stays on
     *  screen, frozen on its last frame, until the tile shows live pictures of its own. False when the channel cannot carry on as a preview. */
    fun handOver(): Boolean {
        if (released || handed) return handed
        val keep = ts == null && !channel.vod && !paused && player.playbackState == Player.STATE_READY &&
            m.ui("preview", m.previewDefault) == "on" && !m.settingsOpen
        if (!keep) return false
        handed = true
        player.removeListener(listener)
        m.handoff?.second?.release()
        loads.full = false; m.handoff = channel.id to player
        m.handoffCatchup = origin != 0L; m.handoffOrigin = origin
        return true
    }

    private var noKeep = false
    /** Playback ends here and now: sound and picture. (release() may instead give a live channel on to the preview tile.) */
    fun stopDead() { noKeep = true; try { player.volume = 0f } catch (_: Exception) {}; release() }

    fun release() {
        if (handed) { released = true; return }      // already with the preview tile
        if (released) return                         // stopped already (Stop, or Back with no preview to carry on in)
        released = true
        if (reopening) { try { leveller?.release() } catch (_: Exception) {}; ts?.stop(); ts = null; player.release(); return }
        if (channel.vod) try { m.saveProgress(channel, player.currentPosition, player.duration) } catch (_: Exception) {}
        // A live channel that is still playing carries on as the preview picture: no new connection, no gap.
        val keep = !noKeep && ts == null && !channel.vod && !paused && player.playbackState == Player.STATE_READY &&
            m.previewActive && m.ui("preview", m.previewDefault) == "on" && !m.settingsOpen
        if (keep) {
            player.removeListener(listener)
            m.handoff?.second?.release()
            loads.full = false; m.handoff = channel.id to player
            m.handoffCatchup = origin != 0L; m.handoffOrigin = origin      // a programme from catch-up carries on in the tile too, as that programme
        } else { try { leveller?.release() } catch (_: Exception) {}; ts?.stop(); ts = null; player.release() }
    }
    private var resumed = false
    /** The provider's catch-up failed for this channel: stop offering it, and stay inside the kept part. */
    private var catchupFailed = false
    /** Rewinding live TV (Settings > Rewind live channels): the window in minutes, 0 = off. */
    private val rewindMin = if (channel.vod) 0 else m.ui("rewind", "off").toIntOrNull() ?: 0
    private var ts: TimeShift? = null
    private var reconnects = 0
    private var lastReconnect = 0L
    private var quickRetries = 0
    private var retryToken = 0
    private var lastErr = ""
    /** The provider answered 460 (or 429): it turned the app away, which is not a broken channel. */
    private var refusedCode = 0

    private fun open(urls: List<String>) { cands = urls; ci = 0; Decoders.soft = channel.id in Decoders.channels; start() }

    /** Stopped because the app is off the screen, and where to go on from (0 = live). */
    private var parked = false
    private var parkedAt = 0L
    private fun park(at: Long) {
        parked = true; parkedAt = at
        player.stop()
        if (!m.recordedFrom(player)) { ts?.stop(); ts = null }
    }
    /** The app has left the screen, or a recording ended while it was off it. */
    fun appLeft() {
        if (released || handed) return
        when (leaving(channel.vod, m.recordedFrom(player), ts != null)) {
            Leaving.PAUSE -> if (!paused) { m.saveProgress(channel, player.currentPosition, player.duration); player.pause(); paused = true }
            Leaving.MUTE -> player.volume = 0f
            Leaving.STOP -> park(when { parked -> parkedAt; origin != 0L -> wall(); paused && canRewind -> pausedAt; else -> 0L })
        }
    }
    fun appBack() {
        if (released || handed || channel.vod) return
        if (!holdForPicture) player.volume = 1f
        if (!parked) return
        parked = false
        val kept = ts      // a recording still reads it: catch-up would end that
        if (kept != null) {
            start()
            if (parkedAt != 0L) player.seekTo((parkedAt - kept.windowStartWall()).coerceAtLeast(0)) else player.seekToDefaultPosition()
        } else if (parkedAt != 0L) openCatchup(parkedAt) else goLive()
    }

    private fun start() {
        if (m.away && !channel.vod && !m.recordedFrom(player)) { park(if (parked) parkedAt else origin); return }
        openedAt = SystemClock.uptimeMillis(); openedFirst = openedAt; gotPicture = false
        synchronized(framePts) { frameN = 0 }; fps = 0; matchedRate = 0
        // A catch-up stream can start its sound a second or three before its first complete picture: the player shows one frame and holds it
        // while the sound runs on. Keep the sound off, and the buffering ring up, until the picture is moving, then let both go together.
        if (origin != 0L) {
            holdForPicture = true; buffering = true; player.volume = 0f
            m.viewModelScope.launch {
                val o = openedFirst
                var n = 0; var prev = -1
                while (!released && openedFirst == o && n++ < 80) {
                    delay(100)
                    val shown = try { player.videoDecoderCounters?.renderedOutputBufferCount ?: 0 } catch (_: Exception) { 0 }
                    // still rising, not just three pictures and then nothing (a decoder that took the entry point badly stops there)
                    if (shown >= 3 && shown > prev && prev >= 0 && player.playbackState == Player.STATE_READY) break
                    prev = shown
                }
                if (!released && openedFirst == o) {
                    holdForPicture = false; player.volume = 1f; buffering = player.playbackState == Player.STATE_BUFFERING
                }
            }
        } else if (holdForPicture) { holdForPicture = false; player.volume = 1f }
        // Watchdog: a catch-up picture that stops while the sound runs (the log showed 3 pictures, then none, with the player still "ready") is
        // recovered, first by a seek to where it is (the decoder is flushed and starts again at a keyframe), then by opening it again with only
        // full keyframes counted as entry points.
        if (origin != 0L) m.viewModelScope.launch {
            val o = openedFirst; var last = -1; var still = 0; var stage = 0
            delay(2500)
            while (!released && openedFirst == o) {
                delay(1000)
                if (paused || player.playbackState != Player.STATE_READY) { still = 0; continue }
                val n = try { player.videoDecoderCounters?.renderedOutputBufferCount ?: 0 } catch (_: Exception) { 0 }
                if (n != last) { last = n; still = 0; continue }
                if (++still < 3) continue
                still = 0; stage++
                if (stage == 1) player.seekTo(player.currentPosition)
                else if (strict && stage == 2) player.seekTo(player.currentPosition)
                else if (!strict) {
                    strict = true; holdForPicture = false; player.volume = 1f
                    openCatchup(origin + player.currentPosition); return@launch
                } else { note = "The picture stopped. Try another time."; return@launch }
            }
        }
        Dbg.i(TAG) { "open ${safe(cands[ci])}" }
        var startAt = 0L
        if (channel.vod && !resumed) {
            resumed = true
            startAt = if (m.startOver) 0L else m.progress(channel.id)?.first?.takeIf { it > 30_000 } ?: 0L
            m.startOver = false
            if (startAt > 0) { val s = startAt / 1000; note = "Resumed at %d:%02d".format(s / 60, s % 60) }
        }
        val item = MediaItem.fromUri(udpProxyUrl(cands[ci], m.ui("udpproxy", "")))
        if (strict && origin != 0L) player.setMediaSource(androidx.media3.exoplayer.source.DefaultMediaSourceFactory(appCtx, androidx.media3.extractor.DefaultExtractorsFactory()).createMediaSource(item), startAt)
        else player.setMediaItem(item, startAt)
        player.prepare(); player.playWhenReady = !m.away || !channel.vod; paused = !player.playWhenReady
    }

    private fun nextCandidate() {
        if (ci + 1 < cands.size) { ci++; start() }
        else if (refusedCode != 0) note = "Your provider refused the request ($refusedCode). Check your VPN, and whether another device or app is using the same account."
        else if (origin == 0L) note = "Can't play this channel" + if (lastErr.isNotEmpty()) " ($lastErr)" else ""
        else {
            note = "The provider has no catch-up for this channel at that time. Back to live."
            catchupFailed = true
            val o = origin
            m.viewModelScope.launch { delay(2500); if (!released && origin == o) { catchupFailed = false; goLive() } }
        }
    }

    /** The stream ran out: a live stream dropped, or a catch-up stream reached the end of what was asked for. */
    private fun onEnded() {
        Dbg.i(TAG) { "ended (origin=$origin)" }
        if (channel.vod) { m.saveProgress(channel, player.duration, player.duration); m.playing = null; return }
        if (origin == 0L) { goLive(); return }
        val next = origin + player.currentPosition
        if (System.currentTimeMillis() - next < 60_000) goLive() else openCatchup(next)
    }

    private fun liveUrl(): String {
        val u = channel.url
        if (channel.vod || m.ui("stream", "m3u8") != "ts") return u
        return RX_M3U8.replace(u, "$1.ts")
    }

    fun goLive() {
        if (ts != null && origin == 0L && (player.playbackState == Player.STATE_READY || player.playbackState == Player.STATE_BUFFERING)) {
            // back to the live edge inside the kept part: no reconnect
            player.seekToDefaultPosition(); player.play(); paused = false; pausedAt = 0; pending = 0; note = ""
            return
        }
        ts?.stop(); ts = null
        origin = 0; pending = 0; pausedAt = 0; note = ""; strict = false
        val u = liveUrl()
        if (u.startsWith("stalker:")) {
            // a Stalker portal hands out a temporary address for each channel
            val l = m.currentLogin
            note = "Opening…"
            m.viewModelScope.launch {
                val real = withContext(Dispatchers.IO) { try { Stalker.link(l?.server.orEmpty(), l?.user.orEmpty(), u.removePrefix("stalker:")) } catch (e: Exception) { Log.w(TAG, "stalker link: ${e.message}"); null } }
                if (released) return@launch
                if (real != null) { note = ""; open(listOf(real)) } else note = "Can't get this channel from the portal"
            }
        } else if (rewindMin > 0 && u.contains(".m3u8")) {
            val t = TimeShift.create(m.getApplication<android.app.Application>(), u, rewindMin * 60_000L); ts = t
            open(listOf(t.url, splitAuth(u).first))     // if the local copy can't start, the channel's own address follows
        } else open(listOf(splitAuth(u).first))
    }

    private fun openCatchup(t: Long) {
        // A player carried over from the preview tile has played to another surface and was built for a thumbnail: a catch-up stream starts on a
        // new player of this screen's own (it showed one picture and froze on the carried-over one).
        if (adopted != null) { reopening = true; pending = 0; m.reopenAt = t; return }
        // Full keyframes only as entry points: counting recovery points (right for live) left this box's decoder showing 3 pictures and stopping.
        strict = true
        val l = m.currentLogin ?: return
        val sid = channel.streamId ?: return
        val minutes = (((System.currentTimeMillis() - t) / 60_000L) + 15).toInt().coerceIn(30, 24 * 60)
        ts?.stop(); ts = null
        origin = t; pausedAt = 0; note = ""
        open(Xtream.timeshiftUrls(l.server, l.user, l.pass, sid, t, minutes, m.serverOffsetSec, Xmltv.shiftMs))
    }

    /** The wall-clock time on screen now. */
    fun wall(): Long {
        tick  // read so callers recompose
        if (pending != 0L) return pending
        if (origin != 0L) return origin + player.currentPosition
        ts?.let { return minOf(it.wallAt(player.currentPosition), System.currentTimeMillis()) }
        return if (paused && pausedAt != 0L) pausedAt else System.currentTimeMillis()
    }

    fun togglePause() {
        if (paused) {
            paused = false
            if (origin == 0L && ts == null && pausedAt != 0L && canRewind && System.currentTimeMillis() - pausedAt > 4000) openCatchup(pausedAt)
            else player.play()
            pausedAt = 0
        } else {
            player.pause(); paused = true
            pausedAt = if (origin == 0L) System.currentTimeMillis() else 0L
        }
    }

    /** Moves the bar by [deltaMs]; the jump itself waits for [commit]. */
    fun scrub(deltaMs: Long) {
        val tsOn = ts != null && origin == 0L
        val useCatchup = canRewind && !catchupFailed
        if (!useCatchup && !tsOn) {
            if (player.isCurrentMediaItemSeekable) {
                val dur = player.duration.let { if (it > 0) it else Long.MAX_VALUE }
                vpend = ((if (vpend >= 0) vpend else player.currentPosition) + deltaMs).coerceIn(0, dur)
                lastDir = if (deltaMs < 0) -1 else 1
            } else note = "No catch-up on this channel (provider says ${channel.archiveDays} days, login ${m.currentLogin?.kind})"
            return
        }
        val now = System.currentTimeMillis()
        val lo = if (useCatchup) now - archiveMs + 900_000L else ts!!.windowStartWall() + 2000L
        pending = ((if (pending != 0L) pending else wall()) + deltaMs).coerceIn(lo, now)
        lastDir = if (deltaMs < 0) -1 else 1
    }

    fun commit() {
        if (vpend >= 0) { val v = vpend; vpend = -1; player.seekTo(v); return }
        val t = pending
        if (t == 0L) return
        pending = 0
        ts?.let { k ->
            if (origin == 0L) {
                val ws = k.windowStartWall()
                if (t >= ws + 1000) {
                    if (System.currentTimeMillis() - t < 10_000) player.seekToDefaultPosition() else player.seekTo((t - ws).coerceAtLeast(0))
                    player.play(); paused = false; pausedAt = 0; return
                }
            }
        }
        if (System.currentTimeMillis() - t < 20_000) { goLive(); return }
        if (origin != 0L) {
            val rel = t - origin
            if (rel >= 0 && rel <= player.bufferedPosition - 2000) { player.seekTo(rel); player.play(); paused = false; return }
        }
        openCatchup(t)
    }
}



/** The FFmpeg audio decoder (software E-AC-3, AC-3, DTS), looked up by name so a different package in the library only means "not found", not a build error. */
@Suppress("DEPRECATION")
object Ffmpeg {
    private val pkgs = listOf("io.github.anilbeesetti.nextlib.media3ext.ffdecoder", "androidx.media3.decoder.ffmpeg", "org.jellyfin.media3.decoder.ffmpeg", "org.jellyfin.androidx.media3.decoder.ffmpeg")
    private var found: String? = null
    private var searched = false
    /** The classes in this app's code with "ffmpeg" in their name (for the log and the track list). */
    var seen: List<String> = emptyList()
    private fun exists(n: String) = try { Class.forName(n); true } catch (_: Throwable) { false }
    /** The package holding FfmpegAudioRenderer, from the usual names or else by looking through the app's own classes. */
    fun find(ctx: Context): String? {
        if (searched) return found
        searched = true
        found = pkgs.firstOrNull { exists("$it.FfmpegAudioRenderer") }
        if (found == null) try {
            val names = dalvik.system.DexFile(ctx.packageCodePath).entries().toList().filter { it.contains("ffmpeg", ignoreCase = true) }
            seen = names.take(8)
            found = names.firstOrNull { it.endsWith(".FfmpegAudioRenderer") }?.removeSuffix(".FfmpegAudioRenderer")
        } catch (_: Throwable) {}
        return found
    }
    val pkg: String? get() = found
    /** The native part loaded. (A build of the library without an FfmpegLibrary class is taken as loaded once its renderer is found.) */
    private var availableOnce: Boolean? = null
    /** (Asked for again and again while the player's screen redraws, and it looks the answer up by reflection: kept once found.) */
    fun available(): Boolean = availableOnce ?: availableNow().also { if (found != null) availableOnce = it }
    private fun availableNow(): Boolean = found?.let { try { Class.forName("$it.FfmpegLibrary").getMethod("isAvailable").invoke(null) as Boolean } catch (_: ClassNotFoundException) { true } catch (_: Throwable) { false } } ?: false
    fun state(): String = when {
        found == null -> "classes not found in the app" + if (seen.isNotEmpty()) " (similar: ${seen.joinToString()})" else ""
        available() -> "loaded ($found)"
        else -> "found ($found) but its native library did not load"
    }
}
