package app.armchair.tv

import androidx.compose.ui.graphics.drawscope.clipPath
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.layout
import androidx.compose.ui.graphics.graphicsLayer
import android.os.SystemClock
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.foundation.border
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.rememberScrollState
import androidx.compose.animation.core.animateFloat
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.scale
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.input.key.*
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.media3.common.C
import androidx.media3.common.TrackSelectionOverride
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.ui.PlayerView
import coil.compose.AsyncImage
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlin.math.cos
import kotlin.math.sin

private val hmsFmt = java.text.SimpleDateFormat("HH:mm:ss", java.util.Locale.getDefault())
private fun hms(t: Long): String = hmsFmt.format(java.util.Date(t))

private fun mmss(ms: Long): String {
    val s = ms.coerceAtLeast(0) / 1000
    return if (s >= 3600) "%d:%02d:%02d".format(s / 3600, s / 60 % 60, s % 60) else "%d:%02d".format(s / 60, s % 60)
}

// Controls, in the order Left / Right walks them. 10 is the seek bar.
private val ORDER = listOf(11, 1, 2, 3, 4, 5, 0, 9, 7, 8)
private val MENU_TABS = listOf("Video", "Audio", "Subtitles", "Favourites", "Info", "Open in")

private class MRow(val label: String, val on: Boolean = false, val act: () -> Unit = {})

/** A copy of what the video surface shows now (API 24+), or null where that is not possible. Small: the picture is at tile size when this is taken. */
private suspend fun snapshotOf(v: PlayerView?, wanted: Int = 0): androidx.compose.ui.graphics.ImageBitmap? {
    if (android.os.Build.VERSION.SDK_INT < 24) return null
    val sv = v?.videoSurfaceView as? android.view.SurfaceView ?: return null
    if (sv.width <= 0 || sv.height <= 0 || !sv.holder.surface.isValid) return null
    return try {
        // PixelCopy scales to the size of the bitmap it is given: a third of the width is plenty for a tile (and spares a small box a full-screen copy)
        val w = (if (wanted > 0) wanted else sv.width / 3).coerceAtLeast(16)
        val h = (w.toLong() * sv.height / sv.width).toInt().coerceAtLeast(9)
        val bmp = android.graphics.Bitmap.createBitmap(w, h, android.graphics.Bitmap.Config.ARGB_8888)
        val res = kotlinx.coroutines.withTimeoutOrNull(300) {
            kotlinx.coroutines.suspendCancellableCoroutine<Int> { c ->
                android.view.PixelCopy.request(sv, bmp, { r -> if (c.isActive) c.resumeWith(Result.success(r)) }, android.os.Handler(android.os.Looper.getMainLooper()))
            }
        }
        if (res == android.view.PixelCopy.SUCCESS) bmp.asImageBitmap() else null
    } catch (e: Throwable) { null }
}

@Composable
fun PlayerScreen(m: AppModel) {
    val ctx = LocalContext.current
    val ch = m.playing ?: return
    var gen by remember(ch.id) { mutableIntStateOf(0) }      // bumped to open the same channel again on a new player (catch-up from a carried-over one)
    val pb = remember(ch.id, gen) { Playback(ctx, m, ch) }
    LaunchedEffect(m.reopenAt) { val t = m.reopenAt; if (t > 0L) { m.reopenAt = 0L; m.playAt = t; gen++ } }
    DisposableEffect(pb) { m.playback = pb; onDispose { if (m.playback === pb) m.playback = null; pb.release() } }
    LaunchedEffect(pb) {
        var n = 0
        while (true) {
            pb.tick = System.currentTimeMillis(); pb.sampleFps(); delay(250)
            if (ch.vod && ++n % 40 == 0 && pb.player.isPlaying) m.saveProgress(ch, pb.player.currentPosition, pb.player.duration)
        }
    }

    var osdUntil by remember(pb) { mutableLongStateOf(SystemClock.uptimeMillis() + m.uiInt("hudsecs", 4) * 1000L) }
    var padHidden by remember(pb) { mutableStateOf(false) }      // Back closed the controls while paused
    fun poke(ms: Long = m.uiInt("hudsecs", 4) * 1000L) { padHidden = false; osdUntil = SystemClock.uptimeMillis() + ms }
    var menuOn by remember(pb) { mutableStateOf(false) }
    // touch: the controls come up with a tap and go after four seconds (unless paused); this is separate from the remote's controls above
    var touchShown by remember(pb) { mutableStateOf(true) }
    var pokeN by remember(pb) { mutableIntStateOf(0) }
    LaunchedEffect(touchShown, pokeN, pb.paused) { if (touchShown && !pb.paused) { delay(4000); touchShown = false } }
    var tab by remember(pb) { mutableIntStateOf(0) }
    var mi by remember(pb) { mutableIntStateOf(0) }
    var hudFocus by remember(pb) { mutableIntStateOf(10) }
    var typed by remember { mutableStateOf("") }
    // The picture grows out of the guide's preview tile when the player opens, and shrinks back into it on Back (prog 0 = in the tile, 1 = full screen).
    // Its real bounds are animated (a graphics layer cannot scale a video surface). Without a tile on screen, or with Animations off, it is simply full screen.
    val prog = remember { androidx.compose.animation.core.Animatable(if (Th.motionOn && m.tileRect != null) 0f else 1f) }
    var connecting by remember { mutableStateOf(false) }      // a channel opening in the tile, with no picture yet: the tile shows it buffering
    DisposableEffect(Unit) { onDispose { m.grown = false } }
    LaunchedEffect(Unit) {
        if (prog.value < 1f) {
            androidx.compose.runtime.withFrameNanos { }
            // A channel that was not already playing in the preview has to connect first: it starts in the tile and grows once it is playing there
            // (a moment after its first picture), so what grows is never an empty box. 2.5 s at most.
            connecting = !pb.wasAdopted
            val started = !pb.wasAdopted && kotlinx.coroutines.withTimeoutOrNull(2500) {
                kotlinx.coroutines.suspendCancellableCoroutine<Unit> { c ->
                    val l = object : androidx.media3.common.Player.Listener { override fun onRenderedFirstFrame() { if (c.isActive) c.resumeWith(Result.success(Unit)) } }
                    val pl = pb.player; pl.addListener(l)
                    // a timeout cancels this on a background thread, and a player may only be touched from the main one
                    c.invokeOnCancellation { android.os.Handler(android.os.Looper.getMainLooper()).post { try { pl.removeListener(l) } catch (_: Throwable) {} } }
                }
            } != null
            connecting = false
            if (started) delay(300)      // a moment of it playing in the tile, then it grows
            prog.animateTo(1f, androidx.compose.animation.core.tween(growMs(), easing = androidx.compose.animation.core.FastOutSlowInEasing))
        }
        m.grown = true
    }
    val exitKeep = remember { booleanArrayOf(false) }      // Back (the channel carries on in the preview tile), not Stop
    LaunchedEffect(m.exiting) {
        if (!m.exiting) return@LaunchedEffect
        // two frames for the guide to build underneath and report where its tile is; the full-screen picture stays up meanwhile
        androidx.compose.runtime.withFrameNanos { }; androidx.compose.runtime.withFrameNanos { }
        if (m.exitGrow && m.tileRect != null) {
            if (Th.motionOn) prog.animateTo(0f, androidx.compose.animation.core.tween(growMs(), easing = androidx.compose.animation.core.FastOutSlowInEasing))
            else prog.snapTo(0f)
        }
        // The preview tile takes the player now (same stream, no reconnect, no new decoder), and this picture stays up, frozen on its last frame,
        // over the tile's own until that has live pictures: the preview's frame signal then calls finishExit(). 600 ms at most.
        if (exitKeep[0] && m.exitGrow) {
            m.previewActive = true; m.previewCh = if (ch.vod) null else ch
            if (pb.handOver()) { m.docking = true; delay(600) }
        }
        m.finishExit()
    }
    // Back / Stop. The player stays up while its picture shrinks into the tile (Animations on) and hands the channel to the preview (above);
    // with Animations off and nothing to carry on, it lets go at once.
    fun leave(keepPreview: Boolean = false, act: () -> Unit) {
        if (m.exiting) return
        val carryOn = keepPreview && pb.canHandOver()
        if (!ch.vod && !carryOn) {
            // Not carrying on in the preview: playback ends at once (sound and picture), and an empty black picture is what shrinks into the tile.
            try { pb.view?.let { it.setShutterBackgroundColor(android.graphics.Color.BLACK); it.player = null } } catch (_: Throwable) {}
            pb.stopDead()
        }
        if (!Th.motionOn && !carryOn) { act(); return }
        exitKeep[0] = carryOn
        m.exitGrow = !ch.vod; m.exitAct = act; m.exiting = true
    }
    fun commitNumber() { val n = typed.toIntOrNull(); typed = ""; if (n != null && !m.playNumber(n)) pb.note = "No channel $n in this list" }
    LaunchedEffect(typed) { if (typed.isNotEmpty()) { delay(1500); commitNumber() } }
    LaunchedEffect(ch.id) { m.noted(ch) }
    // (the remote-style controls only: a touch screen reads the clock below, in the parts that draw it, so this whole screen is not redrawn four times a second)
    val hudOn = !Th.touch && (pb.pending != 0L || pb.vpend >= 0 || (pb.paused && !padHidden) || (pb.buffering && pb.origin == 0L) || SystemClock.uptimeMillis() < osdUntil + 0 * pb.tick)
    if (!pb.paused && padHidden) padHidden = false
    if (!hudOn && hudFocus != 10) hudFocus = 10

    LaunchedEffect(ch.id) { if (!ch.vod) { delay(m.uiInt("histdelay", 5) * 1000L); m.addRecent(ch) } }
    LaunchedEffect(m.recNote) { if (m.recNote.isNotEmpty()) { pb.note = m.recNote; m.recNote = "" } }
    LaunchedEffect(pb.note) { if (pb.note.isNotEmpty()) { delay(4000); pb.note = "" } }
    // The jump waits a moment after the last key: a little longer going back, where each press moves a lot.
    LaunchedEffect(pb.pending, pb.vpend) {
        if (pb.pending != 0L || pb.vpend >= 0) { delay(if (pb.lastDir < 0) 900 else 400); pb.commit() }
    }
    // Holding Left/Right: one smooth glide, moved a little every frame rather than in jumps on each key repeat.
    var holdDir by remember { mutableIntStateOf(0) }
    val hold = remember { LongArray(2) }          // when the key went down, when it last repeated
    LaunchedEffect(holdDir) {
        if (holdDir == 0) return@LaunchedEffect
        var last = System.nanoTime()
        while (SystemClock.uptimeMillis() - hold[1] < 700) {      // ends at key-up; this only covers a lost key-up
            withFrameNanos { n ->
                val dt = (n - last) / 1_000_000.0; last = n
                val speed = (120.0 + (SystemClock.uptimeMillis() - hold[0]) / 1000.0 * 400.0).coerceAtMost(3000.0)   // seconds per second held
                // the bar is the programme (or film), so a short one would race across: scale to its length (an hour is full speed)
                val spanMs = if (ch.vod) pb.player.duration.coerceAtLeast(0) else m.epg?.now(ch, pb.wall())?.let { it.stop - it.start } ?: 0L
                val k = if (spanMs > 0) (spanMs / 3_600_000.0).coerceIn(0.15, 1.0) else 1.0
                pb.scrub(holdDir * (speed * k * dt).toLong())
            }
        }
        holdDir = 0
    }

    val focus = remember { FocusRequester() }
    LaunchedEffect(Unit) { focus.requestFocus() }
    BackHandler {
        val osdOnly = pb.pending == 0L && !(pb.buffering && pb.origin == 0L) && SystemClock.uptimeMillis() < osdUntil
        when {
            menuOn -> menuOn = false
            // on a phone or tablet Back ends playback altogether
            Th.touch -> leave { m.previewActive = false; m.previewCh = null; m.playing = null }
            // controls showing while paused: Back only closes them, the picture stays paused
            pb.paused && !padHidden -> { padHidden = true; osdUntil = 0L }
            osdOnly -> osdUntil = 0L
            else -> leave(true) { m.previewActive = true; m.previewCh = if (ch.vod) null else ch; m.playing = null }
        }
    }
    val keys = remember { LongArray(2) }   // start of this key run, time of the last event

    fun press(idx: Int) {
        when (idx) {
            11 -> leave { m.previewActive = false; m.previewCh = null; m.playing = null }
            1 -> m.zap(-1)
            5 -> m.zap(1)
            2 -> pb.scrub(-pb.btnMs)
            4 -> pb.scrub(pb.btnMs)
            3 -> pb.togglePause()
            0 -> if (!ch.vod) pb.goLive()
            9 -> if (!ch.vod) { val was = ch.id in m.recording; m.toggleRecord(ch); pb.note = if (was) "Recording stopped" else "Recording started" }
            7 -> { menuOn = true; tab = 0; mi = 0 }
            8 -> m.toggleFav(ch)
        }
    }
    val rowsNow = if (menuOn) menuRows(m, pb, tab) else emptyList()

    WithFs {
        val fs = LocalFs.current
        Box(
            Modifier.fillMaxSize().drawBehind { drawRect(Color.Black, alpha = prog.value) }.focusRequester(focus).focusable()
                .onPreviewKeyEvent { e ->
                    if (e.type == KeyEventType.KeyUp && (e.key == Key.DirectionLeft || e.key == Key.DirectionRight)) hold[1] = 0L   // let go: stop gliding
                    if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
                    val k = e.key
                    if (menuOn) {
                        when (k) {
                            Key.DirectionLeft -> { tab = (tab + MENU_TABS.size - 1) % MENU_TABS.size; mi = 0 }
                            Key.DirectionRight -> { tab = (tab + 1) % MENU_TABS.size; mi = 0 }
                            Key.DirectionUp -> if (mi > 0) mi--
                            Key.DirectionDown -> if (mi < rowsNow.size - 1) mi++
                            Key.DirectionCenter, Key.Enter, Key.NumPadEnter -> if (e.nativeKeyEvent.repeatCount == 0) rowsNow.getOrNull(mi)?.act?.invoke()
                            Key.Back, Key.Escape -> menuOn = false
                            else -> return@onPreviewKeyEvent false
                        }
                        return@onPreviewKeyEvent true
                    }
                    val digit = when (k) { Key.Zero, Key.NumPad0 -> 0; Key.One, Key.NumPad1 -> 1; Key.Two, Key.NumPad2 -> 2; Key.Three, Key.NumPad3 -> 3; Key.Four, Key.NumPad4 -> 4
                        Key.Five, Key.NumPad5 -> 5; Key.Six, Key.NumPad6 -> 6; Key.Seven, Key.NumPad7 -> 7; Key.Eight, Key.NumPad8 -> 8; Key.Nine, Key.NumPad9 -> 9; else -> -1 }
                    if (digit >= 0 && !ch.vod) { if (typed.length < 5) typed += digit; pb.note = "Channel: $typed"; return@onPreviewKeyEvent true }
                    if (typed.isNotEmpty() && (k == Key.DirectionCenter || k == Key.Enter || k == Key.NumPadEnter)) { commitNumber(); return@onPreviewKeyEvent true }
                    if (!ch.vod && e.nativeKeyEvent.repeatCount == 0) when (k) {
                        Key.L -> { if (!m.playLast()) pb.note = "No previous channel"; return@onPreviewKeyEvent true }
                        Key.G -> { pb.goLive(); return@onPreviewKeyEvent true }
                        Key.R -> { val was = ch.id in m.recording; m.toggleRecord(ch); pb.note = if (was) "Recording stopped" else "Recording started"; return@onPreviewKeyEvent true }
                        else -> {}
                    }
                    when (k) {
                        Key.DirectionLeft, Key.DirectionRight -> {
                            val dir = if (k == Key.DirectionLeft) -1 else 1
                            if (hudFocus == 10 || !hudOn) {
                                val t = SystemClock.uptimeMillis()
                                if (e.nativeKeyEvent.repeatCount == 0) { hold[0] = t; hold[1] = 0L; holdDir = 0; pb.scrub(dir * pb.skipMs) }   // a tap: one step
                                else { hold[1] = t; if (holdDir != dir) holdDir = dir }                                                        // held: the glide takes over
                            } else {
                                val ord = ORDER.filter { !ch.vod || it != 9 }
                                val i = ord.indexOf(hudFocus).coerceAtLeast(0)
                                hudFocus = ord[(i + dir).coerceIn(0, ord.size - 1)]
                            }
                            poke(); true
                        }
                        // the seek bar is drawn above the buttons: Up goes to the bar, Down to the buttons (never changes the channel)
                        Key.DirectionUp -> { if (hudOn) hudFocus = 10; poke(); true }
                        Key.DirectionDown -> { if (hudOn && hudFocus == 10) hudFocus = 3; poke(); true }
                        Key.ChannelUp, Key.PageUp -> { m.zap(-1); true }
                        Key.ChannelDown, Key.PageDown -> { m.zap(1); true }
                        Key.Menu -> { menuOn = true; tab = 0; mi = 0; true }
                        Key.MediaRewind -> { pb.scrub(-60_000); poke(); true }
                        Key.MediaFastForward -> { pb.scrub(60_000); poke(); true }
                        Key.MediaPlayPause, Key.MediaPlay, Key.MediaPause -> { pb.togglePause(); poke(); true }
                        Key.DirectionCenter, Key.Enter, Key.NumPadEnter -> {
                            if (e.nativeKeyEvent.repeatCount == 0) {
                                if (!hudOn) { /* first press only brings up the controls */ }
                                else if (hudFocus != 10) press(hudFocus)
                                else if (pb.pending != 0L || pb.vpend >= 0) pb.commit() else pb.togglePause()
                            }
                            poke(); true
                        }
                        else -> false
                    }
                }
        ) {
            val cornerPx = with(androidx.compose.ui.platform.LocalDensity.current) { (fs * Th.cr * 0.6f).toPx() }      // the preview tile's corner radius
            val portraitNow = androidx.compose.ui.platform.LocalConfiguration.current.let { it.screenHeightDp > it.screenWidthDp }
            AndroidView(
                factory = { c ->
                    (android.view.LayoutInflater.from(c).inflate(if (fullScreenTexture(m.ui("videoview", "auto"), Th.lowEnd, m.ui("fps", "off") == "on", Th.touch && android.os.Build.SUPPORTED_ABIS.none { it.startsWith("x86") })) R.layout.preview_view else R.layout.preview_view_surface, null) as PlayerView).apply {
                        useController = false; setShutterBackgroundColor(android.graphics.Color.TRANSPARENT); player = pb.player; pb.view = this; tag = pb.player
                        resizeMode = when (m.ui("aspect", "fit")) {
                            "fill" -> androidx.media3.ui.AspectRatioFrameLayout.RESIZE_MODE_FILL
                            "zoom" -> androidx.media3.ui.AspectRatioFrameLayout.RESIZE_MODE_ZOOM
                            else -> androidx.media3.ui.AspectRatioFrameLayout.RESIZE_MODE_FIT }
                        // Subtitles are drawn by our own view, with every cue reduced to plain text, so
                        // styled (ASS/SSA) ones take the same size, height and colour as SubRip.
                        subtitleView?.visibility = android.view.View.GONE
                        val sv = androidx.media3.ui.SubtitleView(c)
                        overlayFrameLayout?.addView(sv)
                        pb.player.addListener(cueListener(sv))
                        applySubs(sv, m, portraitNow)
                        isFocusable = false; isFocusableInTouchMode = false
                        descendantFocusability = android.view.ViewGroup.FOCUS_BLOCK_DESCENDANTS
                    }
                },
                update = {
                    if (!pb.isReleased) {
                        if (it.tag !== pb.player) {      // a new player (catch-up opened on one of its own): this view carries on with it
                            it.tag = pb.player; pb.view = it
                            (it.overlayFrameLayout?.getChildAt(0) as? androidx.media3.ui.SubtitleView)?.let { v -> pb.player.addListener(cueListener(v)) }
                        }
                        it.player = pb.player      // (not after Stop: it is empty and black then)
                    }
                    (it.overlayFrameLayout?.getChildAt(0) as? androidx.media3.ui.SubtitleView)?.let { v ->
                        // the screen redraws four times a second for the clock: only touch the subtitle view when its settings changed
                        val key = "${m.ui("subsize", "100")}|${m.ui("subpos", "low")}|$portraitNow"
                        if (v.tag != key) { v.tag = key; applySubs(v, m, portraitNow) }
                    }
                },
                // The tile's own picture is 2 px bigger than the tile on every side (it is clipped there), so this one is too while it is small, and clips
                // to the tile's edge (rounded, as the tile is), easing to a plain full-screen picture as it grows: no jump when the tile takes over.
                modifier = Modifier
                    .offset { val r = m.tileRect; val p = prog.value
                        if (r == null || p >= 0.999f) androidx.compose.ui.unit.IntOffset.Zero
                        else { val o = 2f * (1f - p); androidx.compose.ui.unit.IntOffset(Math.round(r.left * (1f - p) - o), Math.round(r.top * (1f - p) - o)) } }
                    .drawWithContent {
                        val p = prog.value
                        if (m.tileRect != null && p < 0.999f) {
                            val o = 2f * (1f - p)
                            val path = androidx.compose.ui.graphics.Path().apply {
                                addRoundRect(androidx.compose.ui.geometry.RoundRect(o, o, size.width - o, size.height - o, androidx.compose.ui.geometry.CornerRadius(cornerPx * (1f - p))))
                            }
                            clipPath(path) { this@drawWithContent.drawContent() }
                        } else drawContent()
                    }
                    .layout { measurable, c ->
                        val W = c.maxWidth; val H = c.maxHeight
                        val r = m.tileRect; val p = prog.value
                        if (r == null || p >= 0.999f) { val pl = measurable.measure(androidx.compose.ui.unit.Constraints.fixed(W, H)); layout(W, H) { pl.place(0, 0) } }
                        else {
                            val o = 2f * (1f - p)
                            val w = Math.round(r.width + 2 * o + (W - r.width) * p).coerceAtLeast(1); val h = Math.round(r.height + 2 * o + (H - r.height) * p).coerceAtLeast(1)
                            val pl = measurable.measure(androidx.compose.ui.unit.Constraints.fixed(w, h))
                            layout(w, h) { pl.place(0, 0) }
                        }
                    }
            )
            // the same ring as full screen, in the tile, while the channel connects: the app plainly is working
            if (connecting) m.tileRect?.let { r ->
                val dens = androidx.compose.ui.platform.LocalDensity.current
                Box(Modifier.offset { androidx.compose.ui.unit.IntOffset(Math.round(r.left), Math.round(r.top)) }
                        .size(with(dens) { r.width.toDp() }, with(dens) { r.height.toDp() })) { BufferRing(0.6f) }
            }
            // touch: tap shows or hides the controls, double-tap seeks, and a swipe up or down on the left edge changes brightness, on the right the volume
            if (Th.touch) TouchGestures(pb, onTap = { if (menuOn) menuOn = false else { touchShown = !touchShown; pokeN++ } },
                onSeek = { dir -> pb.scrub(dir * pb.skipMs) })     // a double-tap seeks without bringing the controls up
            // the controls come in once the picture is nearly full size, and go first on the way back
            Box(Modifier.fillMaxSize().graphicsLayer { alpha = if (m.exiting) 0f else ((prog.value - 0.7f) / 0.3f).coerceIn(0f, 1f) }) {
            if (pb.buffering) BufferRing()
            if (Th.touch) TouchHud(m, pb, touchShown && !menuOn) { i -> pokeN++; press(i) }
            else if (hudOn) Hud(m, pb, hudFocus)
            Toast(pb)
            if (menuOn) { if (Th.touch) TouchTrackMenu(m, pb, tab, { t -> tab = t; mi = 0 }) { menuOn = false } else TrackMenu(rowsNow, tab, mi) }
            }
        }
    }
}

/** Waiting for data: a ring of dots turning over the picture, as on the desktop app. */
@Composable
private fun BufferRing(scale: Float = 1f) {
    val fs = LocalFs.current
    val turn by androidx.compose.animation.core.rememberInfiniteTransition(label = "buffer").animateFloat(
        0f, 360f, androidx.compose.animation.core.infiniteRepeatable(androidx.compose.animation.core.tween(1100, easing = androidx.compose.animation.core.LinearEasing)), label = "turn")
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        val unit = fs * 0.4f * scale
        androidx.compose.foundation.Canvas(Modifier.size(unit * 9)) {
            val u = unit.toPx()
            drawRoundRect(Color(0x99000000), cornerRadius = androidx.compose.ui.geometry.CornerRadius(size.width * 0.14f))
            rotate(turn) {
                for (i in 0 until 10) {
                    val a = i * 2 * Math.PI / 10
                    drawCircle(Color.White.copy(alpha = 0.12f + 0.88f * i / 9f), radius = u * 0.35f,
                        center = androidx.compose.ui.geometry.Offset(size.width / 2 + (Math.cos(a) * u * 2.4).toFloat(), size.height / 2 + (Math.sin(a) * u * 2.4).toFloat()))
                }
            }
        }
    }
}

@Composable
private fun Toast(pb: Playback) {
    val fs = LocalFs.current
    val text = when {
        pb.note.isNotEmpty() -> pb.note
        else -> ""
    }
    if (text.isEmpty()) return
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.TopCenter) {
        Box(Modifier.padding(top = fs * 5f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(Color(0xE6101012)).padding(horizontal = fs * 1.5f, vertical = fs * 0.6f)) {
            Text(text, color = if (pb.note.isNotEmpty()) Color(0xFFFFB4A8) else Color.White, fontSize = fsp(if (pb.note.isNotEmpty()) 1.1f else 1.6f), fontWeight = if (pb.note.isEmpty()) FontWeight.Bold else FontWeight.Normal)
        }
    }
}

@Composable
private fun Hud(m: AppModel, pb: Playback, focus: Int, onPress: ((Int) -> Unit)? = null) {
    val fs = LocalFs.current
    val ch = pb.channel
    val wall = pb.wall()
    val vod = ch.vod
    val prog = if (vod) null else m.epg?.now(ch, wall)
    val nowMs = System.currentTimeMillis()
    val behind = (nowMs - wall).coerceAtLeast(0)
    val nx = if (prog != null) m.epg?.after(ch, prog.stop) else null
    val span = if (vod) pb.player.duration.coerceAtLeast(0) else if (prog != null) prog.stop - prog.start else 0L
    val done = if (vod) (if (pb.vpend >= 0) pb.vpend else pb.player.currentPosition).coerceIn(0, span.coerceAtLeast(0)) else if (prog != null) (wall - prog.start).coerceIn(0, span) else 0L
    // the bar follows a critically damped spring, so scrubbing glides (a new press mid-move just changes where it is heading)
    val fracTarget = if (span > 0) done.toFloat() / span else 0f
    val frac by androidx.compose.animation.core.animateFloatAsState(fracTarget,
        if (Th.motionOn) androidx.compose.animation.core.spring(dampingRatio = 1f, stiffness = 140f) else androidx.compose.animation.core.snap(), label = "seekfrac")
    val scrubbing = pb.pending != 0L || pb.vpend >= 0
    val seekOn = focus == 10

    Box(Modifier.fillMaxSize()) {
        // top bar
        Box(Modifier.fillMaxWidth().height(fs * 4f).background(Brush.verticalGradient(listOf(Th.veil(Color(0xCC000000)), Color.Transparent))))
        Text(ch.group, color = Th.hvText, fontSize = fsp(1.3f), maxLines = 1, overflow = TextOverflow.Ellipsis,
            modifier = Modifier.padding(start = fs * 2f, top = fs).fillMaxWidth(0.6f))
        Text(clock(nowMs), color = Th.hvText, fontSize = fsp(1.3f), modifier = Modifier.align(Alignment.TopEnd).padding(end = fs * 2f, top = fs))

        // bottom panel
        Box(Modifier.align(Alignment.BottomStart).fillMaxWidth().height(fs * 21f).background(
            Brush.verticalGradient(0f to Color.Transparent, 0.55f to Th.veil(Color(0xD9000000)), 1f to Th.veil(Color(0xF5000000)))))
        Column(Modifier.align(Alignment.BottomStart).fillMaxWidth().padding(start = fs * 2.5f, end = fs * 2.5f, bottom = fs * 1.5f)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (ch.logo != null) {
                    Box(Modifier.offset(y = -fs * 0.55f).size(fs * 6.5f).clip(RoundedCornerShape(fs * Th.cr * 0.7f)).background(Color(0x1FFFFFFF)).padding(fs * 0.6f)) {
                        AsyncImage(ch.logo, null, contentScale = ContentScale.Fit, modifier = Modifier.fillMaxSize())
                    }
                    Spacer(Modifier.width(fs * 1.6f))
                }
                Column(verticalArrangement = Arrangement.spacedBy(fs * 0.35f)) {
                    Text(prog?.title ?: ch.name, color = Color.White, fontSize = fsp(2.3f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    if (prog != null) Row(horizontalArrangement = Arrangement.spacedBy(fs)) {
                        val cu = pb.origin != 0L
                        Text("${clock(prog.start)} – ${clock(prog.stop)}" + if (cu) "   (catch-up)" else "", color = Th.hvText2, fontSize = fsp(1.15f))
                        if (!cu && behind < 20_000) Text("${((prog.stop - nowMs) / 60_000L).coerceAtLeast(0)} min", color = Th.hvText2, fontSize = fsp(1.15f))
                    }
                    if (nx != null) Text("Next   ${clock(nx.start)}   ${nx.title}", color = Th.hvMuted, fontSize = fsp(1.05f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                    Row(horizontalArrangement = Arrangement.spacedBy(fs * 0.7f), verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(top = fs * 0.2f)) {
                        if (ch.num > 0) Row(verticalAlignment = Alignment.CenterVertically) {
                            Text("${ch.num}   ", color = Th.hvText, fontSize = fsp(1.05f), fontWeight = FontWeight.Bold)
                            ChannelName(ch.name, Th.hvText, fsp(1.05f))
                        }
                        for (b in badges(pb)) Box(Modifier.border(1.dp, Color(0x66FFFFFF), RoundedCornerShape(4.dp)).padding(horizontal = fs * 0.45f, vertical = fs * 0.17f)) {
                            Text(b, color = Th.hvText2, fontSize = fsp(0.8f))
                        }
                    }
                }
            }
            Spacer(Modifier.height(fs * 0.9f))
            // seek bar
            Box(Modifier.fillMaxWidth().height(fs * 1.6f)) {
                if (span > 0) Text(mmss(done), color = Th.hvText2, fontSize = fsp(0.95f), modifier = Modifier.align(Alignment.CenterStart))
                val seekable = onPress != null && vod && span > 0
                BoxWithConstraints(Modifier.padding(horizontal = fs * 5f).fillMaxWidth().align(Alignment.CenterStart).height(fs * 1.6f)
                    .then(if (seekable) Modifier
                        .pointerInput(span) { detectTapGestures { o -> pb.player.seekTo((span * (o.x / size.width).coerceIn(0f, 1f)).toLong()) } }
                        .pointerInput(span) { detectHorizontalDragGestures { c, _ -> c.consume(); pb.player.seekTo((span * (c.position.x / size.width).coerceIn(0f, 1f)).toLong()) } }
                    else Modifier)) {
                    val w = maxWidth
                    // sized from fs like the desktop bar: a thin track (about 4 px at 1080p) with a round knob
                    val tr = if (seekOn || scrubbing) fs * 0.28f else fs * 0.18f
                    val knob = if (seekOn || scrubbing) fs * 1.1f else fs * 0.93f
                    val col = if (seekOn || scrubbing) Th.accent else Color.White
                    Box(Modifier.align(Alignment.CenterStart).fillMaxWidth().height(tr).clip(RoundedCornerShape(tr / 2)).background(Color(0x40FFFFFF)))
                    Box(Modifier.align(Alignment.CenterStart).width(w * frac).height(tr).clip(RoundedCornerShape(tr / 2)).background(col))
                    Box(Modifier.align(Alignment.CenterStart).offset(w * frac - knob / 2).size(knob).clip(CircleShape).background(col)
                        .then(if (seekOn || scrubbing) Modifier.border(2.dp, Color.White, CircleShape) else Modifier))
                }
                if (span > 0) Text(mmss(span), color = Th.hvText2, fontSize = fsp(0.95f), modifier = Modifier.align(Alignment.CenterEnd))
            }
            Spacer(Modifier.height(fs * 0.3f))
            // buttons (tall enough for the big play/pause button, which was being clipped)
            Box(Modifier.fillMaxWidth().height(fs * 3.7f)) {
                Box(Modifier.align(Alignment.CenterStart)) { HudBtn("stop", focus == 11, click = tap(onPress, 11)) }
                Row(Modifier.align(Alignment.Center), horizontalArrangement = Arrangement.spacedBy(fs * 0.8f), verticalAlignment = Alignment.CenterVertically) {
                    HudBtn("prev", focus == 1, click = tap(onPress, 1)); HudBtn("back", focus == 2, click = tap(onPress, 2))
                    HudBtn(if (pb.paused) "play" else "pause", focus == 3, fs * 3.55f, click = tap(onPress, 3))
                    HudBtn("fwd", focus == 4, click = tap(onPress, 4)); HudBtn("next", focus == 5, click = tap(onPress, 5))
                }
                Row(Modifier.align(Alignment.CenterEnd), horizontalArrangement = Arrangement.spacedBy(fs * 0.6f), verticalAlignment = Alignment.CenterVertically) {
                    val cu = pb.origin != 0L
                    val late = cu || pb.paused || behind >= 8_000
                    val txt = when {
                        cu -> "CATCH-UP" + (if (behind >= 60_000) "  −" + mmss(behind) else "") + "  ▶ LIVE"
                        late -> (if (pb.paused) "PAUSED" else "BEHIND") + (if (behind >= 8_000) "  −" + mmss(behind) else "")
                        else -> "LIVE"
                    }
                    if (!ch.vod) Box(Modifier.clip(RoundedCornerShape(4.dp))
                        .background(if (late) Color(0xFF8A6D00) else Color(0xFFC62828))
                        .then(if (focus == 0) Modifier.border(1.5.dp, Color.White, RoundedCornerShape(4.dp)) else Modifier)
                        .then(if (onPress != null) Modifier.clickable { onPress(0) } else Modifier)
                        .padding(horizontal = fs * 0.7f, vertical = fs * 0.25f)) {
                        Text(txt, color = Color.White, fontSize = fsp(0.9f), fontWeight = FontWeight.Bold)
                    }
                    if (!ch.vod && ch.id in m.recording) Box(Modifier.clip(RoundedCornerShape(4.dp))
                        .background(Color(0x33E53935)).border(1.5.dp, Color(0xFFE53935), RoundedCornerShape(4.dp))
                        .padding(horizontal = fs * 0.6f, vertical = fs * 0.2f)) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Box(Modifier.size(fs * 0.55f).clip(CircleShape).background(Color(0xFFEF5350)))
                            Spacer(Modifier.width(fs * 0.3f))
                            Text("REC", color = Color(0xFFEF5350), fontSize = fsp(0.9f), fontWeight = FontWeight.Bold)
                        }
                    }
                    if (!ch.vod) HudBtn("rec", focus == 9, rec = ch.id in m.recording, click = tap(onPress, 9))
                    HudBtn("tracks", focus == 7, click = tap(onPress, 7))
                    HudBtn("star", focus == 8, star = ch.key in m.favs, click = tap(onPress, 8))
                }
            }
        }
    }
}

/** The controls on a touch screen: a bar along the top (back, title, audio and subtitles, favourite), the transport buttons in the middle and the seek bar
 *  along the bottom. Compact, so they never overlap on a phone held sideways. */
@Composable
private fun TouchHud(m: AppModel, pb: Playback, shown: Boolean, press: (Int) -> Unit) {
    val fs = LocalFs.current
    val ctx = androidx.compose.ui.platform.LocalContext.current
    val ch = pb.channel
    val vod = ch.vod
    // The controls stay built and are only placed or not: showing them is then a layout change, not the work of composing a screenful of buttons
    // in the middle of playback (which is what made the picture catch). Unplaced, they draw nothing and take no touches.
    Box(Modifier.fillMaxSize().layout { mm, c -> val p = mm.measure(c); layout(p.width, p.height) { if (shown) p.place(0, 0) } }) {
        Box(Modifier.align(Alignment.TopStart).fillMaxWidth().height(fs * 5f).background(Brush.verticalGradient(listOf(Color(0xCC000000), Color.Transparent))))
        Row(Modifier.align(Alignment.TopStart).fillMaxWidth().padding(horizontal = fs * 0.6f, vertical = fs * 0.4f), verticalAlignment = Alignment.CenterVertically) {
            HudTitle(m, pb, shown, Modifier.weight(1f))
            HudBtn("cast", false, fs * 3.2f, click = { openCast(ctx) })
            Spacer(Modifier.width(fs * 0.5f))
            HudBtn("tracks", false, fs * 3.2f, click = { press(7) })
            Spacer(Modifier.width(fs * 0.5f))
            HudBtn("star", false, fs * 3.2f, star = ch.key in m.favs, click = { press(8) })
        }
        Row(Modifier.align(Alignment.Center), horizontalArrangement = Arrangement.spacedBy(fs * 1.4f), verticalAlignment = Alignment.CenterVertically) {
            if (!vod) HudBtn("prev", false, fs * 3.4f, click = { press(1) })
            HudBtn("back", false, fs * 3.4f, click = { press(2) })
            HudBtn(if (pb.paused) "play" else "pause", false, fs * 4.8f, click = { press(3) })
            HudBtn("fwd", false, fs * 3.4f, click = { press(4) })
            if (!vod) HudBtn("next", false, fs * 3.4f, click = { press(5) })
        }
        Box(Modifier.align(Alignment.BottomStart).fillMaxWidth().height(fs * 7f).background(Brush.verticalGradient(listOf(Color.Transparent, Color(0xDD000000)))))
        HudBottom(m, pb, press, shown, Modifier.align(Alignment.BottomStart))
    }
}

/** The programme or film title. Redraws as the clock ticks, on its own, so the rest of the controls do not. */
@Composable
private fun HudTitle(m: AppModel, pb: Playback, live: Boolean, modifier: Modifier) {
    val ch = pb.channel
    val prog = if (ch.vod) null else m.epg?.now(ch, if (live) pb.wall() else System.currentTimeMillis())
    Text(if (ch.vod) ch.name else (prog?.title ?: ch.name), color = Color.White, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold, maxLines = 1,
        overflow = TextOverflow.Ellipsis, modifier = modifier)
}

/** The progress bar and the buttons along the bottom: the only part that changes every quarter second. */
@Composable
private fun HudBottom(m: AppModel, pb: Playback, press: (Int) -> Unit, live: Boolean, modifier: Modifier) {
    val fs = LocalFs.current
    val ctx = androidx.compose.ui.platform.LocalContext.current
    val ch = pb.channel
    val vod = ch.vod
    val wall = if (live) pb.wall() else System.currentTimeMillis()      // hidden: no reading of the clock, so no redrawing
    val prog = if (vod) null else m.epg?.now(ch, wall)
    val span = if (vod) pb.player.duration.coerceAtLeast(0) else if (prog != null) prog.stop - prog.start else 0L
    val done = if (vod) pb.player.currentPosition.coerceIn(0, span.coerceAtLeast(0)) else if (prog != null) (wall - prog.start).coerceIn(0, span) else 0L
    val frac = if (span > 0) (done.toFloat() / span).coerceIn(0f, 1f) else 0f
    val behind = (System.currentTimeMillis() - wall).coerceAtLeast(0)
    val seekable = vod && span > 0
    var drag by remember { mutableFloatStateOf(-1f) }      // where the bar is held, as a share of it; -1 when it is not
        Column(modifier.fillMaxWidth().padding(horizontal = fs * 1.2f, vertical = fs * 0.5f)) {
            if (!vod) {
                val nx = if (prog != null) m.epg?.after(ch, prog.stop) else null
                if (nx != null) Text("Next   ${clock(nx.start)}   ${nx.title}", color = Color(0xCCFFFFFF), fontSize = fsp(0.85f), maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (span > 0) Text(mmss(if (drag >= 0f) (span * drag).toLong() else done), color = Color.White, fontSize = fsp(0.85f))
                // The whole strip is the handle (a finger is not a mouse pointer): the thumb grows and a time bubble follows it while it is held, and the
                // film jumps once it is let go (seeking at every touch event would make the picture stutter).
                BoxWithConstraints(Modifier.weight(1f).height(fs * 3.6f)
                    .then(if (seekable) Modifier
                        .pointerInput(span) {
                            val pad = (fs * 0.8f).toPx()
                            detectTapGestures { o -> pb.player.seekTo((span * ((o.x - pad) / (size.width - 2 * pad)).coerceIn(0f, 1f)).toLong()); press(-1) }
                        }
                        .pointerInput(span) {
                            val pad = (fs * 0.8f).toPx()
                            fun at(x: Float) = ((x - pad) / (size.width - 2 * pad)).coerceIn(0f, 1f)
                            detectHorizontalDragGestures(
                                onDragStart = { o -> drag = at(o.x); press(-1) },
                                onDragEnd = { if (drag >= 0f) pb.player.seekTo((span * drag).toLong()); drag = -1f },
                                onDragCancel = { drag = -1f },
                                onHorizontalDrag = { c, _ -> c.consume(); drag = at(c.position.x); press(-1) })
                        }
                    else Modifier)) {
                    val w = maxWidth - fs * 1.6f
                    val shownFrac = if (drag >= 0f) drag else frac
                    val held = drag >= 0f
                    val trackH = fs * (if (held) 0.45f else 0.25f)
                    Box(Modifier.align(Alignment.CenterStart).padding(horizontal = fs * 0.8f).fillMaxWidth().height(trackH).clip(RoundedCornerShape(50)).background(Color(0x55FFFFFF)))
                    Box(Modifier.align(Alignment.CenterStart).padding(start = fs * 0.8f).width(w * shownFrac).height(trackH).clip(RoundedCornerShape(50)).background(Th.accent))
                    if (seekable) {
                        val thumb = fs * (if (held) 1.9f else 1.2f)
                        Box(Modifier.align(Alignment.CenterStart).offset(fs * 0.8f + w * shownFrac - thumb / 2).size(thumb).clip(CircleShape).background(Th.accent))
                        if (held) Box(Modifier.align(Alignment.CenterStart).offset(fs * 0.8f + w * shownFrac - fs * 2.2f, -fs * 2.6f).width(fs * 4.4f).clip(RoundedCornerShape(fs * 0.6f)).background(Color(0xDD000000)).padding(vertical = fs * 0.35f),
                            contentAlignment = Alignment.Center) { Text(mmss((span * drag).toLong()), color = Color.White, fontSize = fsp(1f), fontWeight = FontWeight.Bold) }
                    }
                }
                if (span > 0) Text(mmss(span), color = Color.White, fontSize = fsp(0.85f))
                if (!vod) {
                    val late = pb.origin != 0L || pb.paused || behind >= 8_000
                    Spacer(Modifier.width(fs * 0.8f))
                    Box(Modifier.clip(RoundedCornerShape(4.dp)).background(if (late) Color(0xFF8A6D00) else Color(0xFFC62828)).clickable { press(0) }.padding(horizontal = fs * 0.7f, vertical = fs * 0.3f)) {
                        Text(if (late) "GO LIVE" else "LIVE", color = Color.White, fontSize = fsp(0.8f), fontWeight = FontWeight.Bold)
                    }
                    Spacer(Modifier.width(fs * 0.5f))
                    HudBtn("rec", false, fs * 2.8f, rec = ch.id in m.recording, click = { press(9) })
                }
                Spacer(Modifier.width(fs * 0.6f))
                val cfg = androidx.compose.ui.platform.LocalConfiguration.current
                val sideways = cfg.screenWidthDp > cfg.screenHeightDp
                HudBtn(if (sideways) "shrink" else "full", false, fs * 2.8f, click = {
                    ctx.activity()?.requestedOrientation = if (sideways) android.content.pm.ActivityInfo.SCREEN_ORIENTATION_PORTRAIT else android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                })
            }
        }
}

/** A tap on a control button on a touch screen (null on a remote, where the keys do it). */
private fun tap(onPress: ((Int) -> Unit)?, idx: Int): (() -> Unit)? = onPress?.let { f -> { f(idx) } }

private fun badges(pb: Playback): List<String> {
    val p = pb.player
    val out = ArrayList<String>()
    val v = p.videoFormat
    if (v != null && v.height > 0) {
        out += when { v.height >= 2000 -> "4K"; v.height >= 1000 -> "FHD"; v.height >= 700 -> "HD"; else -> "SD" }
        if (v.frameRate > 0) out += "${Math.round(v.frameRate)} FPS" else if (pb.fps > 0) out += "${pb.fps} FPS"
    }
    val a = p.audioFormat
    if (a != null && a.channelCount > 0) out += when (a.channelCount) { 1 -> "MONO"; 2 -> "STEREO"; 6 -> "5.1"; 8 -> "7.1"; else -> "${a.channelCount} CH" }
    if (pb.decoder.isNotEmpty()) out += if (pb.decoderIsSoftware) "SW" else "HW"
    return out
}

@Composable
private fun HudBtn(kind: String, on: Boolean, d: Dp = LocalFs.current * 2.6f, star: Boolean = false, rec: Boolean = false, click: (() -> Unit)? = null) {
    Box(contentAlignment = Alignment.Center) {
        Box(Modifier.size(d).scale(if (on) 1.12f else 1f).clip(CircleShape).then(if (click != null) Modifier.clickable { click() } else Modifier)
            .background(if (on) Th.accent else if (Th.touch) Color(0xB0000000) else Color(0x26FFFFFF)), contentAlignment = Alignment.Center) {
            HudIcon(kind, if (on) Th.bg else if (rec) Color(0xFFEF5350) else if (star) Th.star else Color.White, d * 0.5f, star && !on)
        }
    }
}

@Composable
internal fun HudIcon(kind: String, color: Color, size: Dp, filledStar: Boolean) {
    Canvas(Modifier.size(size)) {
        val u = this.size.minDimension / 24f
        fun poly(vararg p: Float) {
            val path = Path().apply { moveTo(p[0] * u, p[1] * u); var i = 2; while (i < p.size) { lineTo(p[i] * u, p[i + 1] * u); i += 2 }; close() }
            drawPath(path, color)
        }
        fun rect(x: Float, y: Float, w: Float, h: Float) = drawRect(color, Offset(x * u, y * u), Size(w * u, h * u))
        when (kind) {
            "stop" -> rect(6.5f, 6.5f, 11f, 11f)
            "rec" -> {      // a ring with a dot in it, like the desktop's ◉
                drawCircle(color, 8.2f * u, Offset(12f * u, 12f * u), style = androidx.compose.ui.graphics.drawscope.Stroke(width = 2.2f * u))
                drawCircle(color, 4.2f * u, Offset(12f * u, 12f * u))
            }
            "play" -> poly(7f, 4f, 7f, 20f, 20f, 12f)
            "pause" -> { rect(3.4f, 3.6f, 6.2f, 16.8f); rect(14.4f, 3.6f, 6.2f, 16.8f) }
            "prev" -> { rect(4f, 4f, 3f, 16f); poly(20f, 4f, 20f, 20f, 8f, 12f) }
            "next" -> { rect(17f, 4f, 3f, 16f); poly(4f, 4f, 4f, 20f, 16f, 12f) }
            "back" -> { poly(12f, 5f, 12f, 19f, 2f, 12f); poly(22f, 5f, 22f, 19f, 12f, 12f) }
            "fwd" -> { poly(2f, 5f, 2f, 19f, 12f, 12f); poly(12f, 5f, 12f, 19f, 22f, 12f) }
            "tracks" -> {   // sliders, as on the desktop: three bars with a knob each
                rect(3f, 5.4f, 18f, 1.8f); rect(3f, 11.1f, 18f, 1.8f); rect(3f, 16.8f, 18f, 1.8f)
                drawCircle(color, 2.7f * u, Offset(15f * u, 6.3f * u)); drawCircle(color, 2.7f * u, Offset(8f * u, 12f * u)); drawCircle(color, 2.7f * u, Offset(13f * u, 17.7f * u))
            }
            "full", "shrink" -> {     // four corners, pointing out to go full screen and in to come back
                val st = androidx.compose.ui.graphics.drawscope.Stroke(width = 2f * u, cap = androidx.compose.ui.graphics.StrokeCap.Round, join = androidx.compose.ui.graphics.StrokeJoin.Round)
                fun l(vararg p: Float) = drawPath(Path().apply { moveTo(p[0] * u, p[1] * u); var i = 2; while (i < p.size) { lineTo(p[i] * u, p[i + 1] * u); i += 2 } }, color, style = st)
                if (kind == "full") { l(3f, 9f, 3f, 3f, 9f, 3f); l(15f, 3f, 21f, 3f, 21f, 9f); l(21f, 15f, 21f, 21f, 15f, 21f); l(9f, 21f, 3f, 21f, 3f, 15f) }
                else { l(9f, 3f, 9f, 9f, 3f, 9f); l(21f, 9f, 15f, 9f, 15f, 3f); l(15f, 21f, 15f, 15f, 21f, 15f); l(3f, 15f, 9f, 15f, 9f, 21f) }
            }
            "cast" -> {     // a screen with waves coming into its corner
                val st = androidx.compose.ui.graphics.drawscope.Stroke(width = 1.9f * u)
                drawPath(Path().apply { moveTo(3f * u, 9f * u); lineTo(3f * u, 5f * u); lineTo(21f * u, 5f * u); lineTo(21f * u, 19f * u); lineTo(13f * u, 19f * u) }, color, style = st)
                for (r in listOf(4.5f, 9f)) drawArc(color, -90f, 90f, false, Offset((3f - r) * u, (19f - r) * u), Size(2 * r * u, 2 * r * u), style = st)
                drawCircle(color, 1.3f * u, Offset(3f * u, 19f * u))
            }
            "cog" -> {      // a ring with eight teeth
                drawCircle(color, 5.2f * u, Offset(12f * u, 12f * u), style = androidx.compose.ui.graphics.drawscope.Stroke(width = 2.3f * u))
                for (i in 0 until 8) {
                    val a = i * Math.PI / 4
                    drawLine(color, Offset((12f + 7f * cos(a).toFloat()) * u, (12f + 7f * sin(a).toFloat()) * u), Offset((12f + 10f * cos(a).toFloat()) * u, (12f + 10f * sin(a).toFloat()) * u), 2.6f * u)
                }
            }
            "star" -> {
                val p = ArrayList<Float>()
                for (i in 0 until 10) {
                    val r = if (i % 2 == 0) 10f else 4.2f
                    val a = Math.PI / 2 + i * Math.PI / 5
                    p += 12f + r * cos(a).toFloat(); p += 12.5f - r * sin(a).toFloat()
                }
                poly(*p.toFloatArray())
            }
        }
    }
}

@Composable
private fun TrackMenu(rows: List<MRow>, tab: Int, idx: Int, onTab: ((Int) -> Unit)? = null, onRow: ((Int) -> Unit)? = null) {
    val fs = LocalFs.current
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.CenterEnd) {
        Box(Modifier.padding(end = fs * 2f).size(fs * 32f, fs * 24f).clip(RoundedCornerShape(fs * Th.cr * 0.8f)).background(Th.popup)
            .border(1.dp, Color(0x33FFFFFF), RoundedCornerShape(fs * Th.cr * 0.8f))
            .then(if (onRow != null) Modifier.pointerInput(Unit) { detectTapGestures { } } else Modifier)) {      // a touch on the panel is not a touch on the picture behind it
            Row(Modifier.fillMaxWidth().padding(start = fs * 1.2f, end = fs * 1.2f, top = fs * 0.9f), horizontalArrangement = Arrangement.SpaceBetween) {
                MENU_TABS.forEachIndexed { i, n ->
                    Column(Modifier.width(IntrinsicSize.Max).then(if (onTab != null) Modifier.clickable { onTab(i) }.padding(vertical = fs * 0.3f) else Modifier), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        Text(n, color = if (i == tab) Color.White else Th.hvMuted, fontSize = fsp(1.1f), maxLines = 1, softWrap = false, fontWeight = if (i == tab) FontWeight.Bold else FontWeight.Normal)
                        Box(Modifier.fillMaxWidth().height(3.dp).background(if (i == tab) Th.accent else Color.Transparent))
                    }
                }
            }
            Column(Modifier.padding(start = fs * 0.8f, end = fs * 0.8f, top = fs * 3.6f, bottom = fs * 0.8f).fillMaxSize()) {
                if (rows.isEmpty()) Text(if (tab == 2) "This stream has no subtitle tracks." else "None available", color = Th.hvMuted, fontSize = fsp(1f),
                    modifier = Modifier.padding(top = fs * 3f).fillMaxWidth())
                // keep the chosen row in view: show a window of rows around it
                val per = 8
                val first = (idx - per + 1).coerceAtLeast(0).let { if (idx < per) 0 else it }
                rows.drop(first).take(per).forEachIndexed { j, r ->
                    val here = first + j == idx
                    Box(Modifier.fillMaxWidth().height(fs * 2.4f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (here) Th.accent else Color.Transparent)
                        .then(if (onRow != null) Modifier.clickable { onRow(first + j) } else Modifier),
                        contentAlignment = Alignment.CenterStart) {
                        Text(r.label, color = if (here) Th.bg else Th.hvText, fontSize = fsp(1.05f), maxLines = 1, overflow = TextOverflow.Ellipsis,
                            modifier = Modifier.padding(start = fs * 0.8f, end = fs * 2.4f))
                        if (r.on) Text(sym("●"), color = if (here) Th.bg else Th.accent, fontSize = fsp(1f), modifier = Modifier.align(Alignment.CenterEnd).padding(end = fs * 0.8f))
                    }
                }
            }
        }
    }
}

/** The same panel for a phone or tablet: a sheet from the bottom (held upright) or from the right (held sideways), with the tabs as chips along the top, a
 *  close button, and tall rows with a tick for the one in use. Tapping a row chooses it; tapping the picture or the cross closes it. */
@Composable
private fun TouchTrackMenu(m: AppModel, pb: Playback, tab: Int, onTab: (Int) -> Unit, onClose: () -> Unit) {
    val fs = LocalFs.current
    pb.tick                                                    // read, so the figures on the Info tab and the ticks follow the player
    val rows = menuRows(m, pb, tab)
    val cfg = androidx.compose.ui.platform.LocalConfiguration.current
    val sideways = cfg.screenWidthDp > cfg.screenHeightDp
    val shape = if (sideways) RoundedCornerShape(topStart = fs * 1.4f, bottomStart = fs * 1.4f) else RoundedCornerShape(topStart = fs * 1.4f, topEnd = fs * 1.4f)
    val none = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }
    Box(Modifier.fillMaxSize().background(Color(0x55000000)).clickable(indication = null, interactionSource = none) { onClose() }) {
        Column(Modifier.align(if (sideways) Alignment.CenterEnd else Alignment.BottomCenter)
            .then(if (sideways) Modifier.fillMaxHeight().width(minOf(fs * 26f, cfg.screenWidthDp.dp * 0.5f)) else Modifier.fillMaxWidth().fillMaxHeight(0.62f))
            .clip(shape).background(Th.popup).clickable(indication = null, interactionSource = none) { }) {      // a touch on the sheet is not a touch on the picture
            if (!sideways) Box(Modifier.align(Alignment.CenterHorizontally).padding(top = fs * 0.6f).width(fs * 3f).height(fs * 0.3f).clip(RoundedCornerShape(50)).background(Color(0x44FFFFFF)))
            Row(Modifier.fillMaxWidth().padding(start = fs * 0.8f, end = fs * 0.4f, top = fs * 0.5f, bottom = fs * 0.3f), verticalAlignment = Alignment.CenterVertically) {
                Row(Modifier.weight(1f).horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
                    MENU_TABS.forEachIndexed { i, n ->
                        Box(Modifier.clip(RoundedCornerShape(50)).background(if (i == tab) Th.accent else Color(0x22FFFFFF)).clickable { onTab(i) }.padding(horizontal = fs * 1.1f, vertical = fs * 0.6f)) {
                            Text(n, color = if (i == tab) Th.bg else Th.hvText, fontSize = fsp(0.95f), maxLines = 1, softWrap = false, fontWeight = if (i == tab) FontWeight.Bold else FontWeight.Normal)
                        }
                    }
                }
                Box(Modifier.size(fs * 3f).clip(CircleShape).clickable { onClose() }, contentAlignment = Alignment.Center) {
                    Text("\u2715", color = Th.hvText, fontSize = fsp(1.2f))
                }
            }
            if (rows.isEmpty()) Text(if (tab == 2) "This stream has no subtitle tracks." else "None available", color = Th.hvMuted, fontSize = fsp(1f), modifier = Modifier.padding(fs * 1.2f))
            androidx.compose.foundation.lazy.LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(horizontal = fs * 0.6f, vertical = fs * 0.3f)) {
                items(rows.size) { n ->
                    val r = rows[n]
                    if (tab == 4) {
                        // the Info tab: a label and its figure, read-only
                        val k = r.label.substringBefore(":", "").trim(); val v = r.label.substringAfter(":", r.label).trim()
                        Row(Modifier.fillMaxWidth().padding(horizontal = fs * 0.6f, vertical = fs * 0.7f), verticalAlignment = Alignment.Top) {
                            Text(k, color = Th.hvMuted, fontSize = fsp(0.95f), modifier = Modifier.width(fs * 9f))
                            Text(v, color = Th.hvText, fontSize = fsp(0.95f), fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
                        }
                    } else {
                        val picks = tab <= 2 && !r.label.startsWith("Volume levelling")
                        Row(Modifier.fillMaxWidth().heightIn(min = fs * 3.4f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (r.on) Th.accent.copy(alpha = 0.16f) else Color.Transparent)
                            .clickable { r.act() }.padding(horizontal = fs * 0.8f, vertical = fs * 0.5f), verticalAlignment = Alignment.CenterVertically) {
                            Text(r.label, color = if (r.on) Th.accent else Th.hvText, fontSize = fsp(1.05f), fontWeight = if (r.on) FontWeight.Bold else FontWeight.Normal, maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                            if (picks) Box(Modifier.padding(start = fs * 0.8f).size(fs * 1.5f).clip(CircleShape).border(2.dp, if (r.on) Th.accent else Color(0x66FFFFFF), CircleShape), contentAlignment = Alignment.Center) {
                                if (r.on) Box(Modifier.size(fs * 0.75f).clip(CircleShape).background(Th.accent))
                            }
                        }
                    }
                }
            }
        }
    }
}

private fun menuRows(m: AppModel, pb: Playback, tab: Int): List<MRow> {
    val p = pb.player
    fun tracks(type: Int, auto: String?): List<MRow> {
        val out = ArrayList<MRow>()
        val none = if (type == C.TRACK_TYPE_TEXT) p.currentTracks.groups.none { it.type == type && it.isSelected }
                   else p.trackSelectionParameters.overrides.keys.none { it.type == type }
        if (auto != null) out += MRow(auto, none) {
            p.trackSelectionParameters = p.trackSelectionParameters.buildUpon().clearOverridesOfType(type)
                .setTrackTypeDisabled(type, type == C.TRACK_TYPE_TEXT).build()
        }
        for (g in p.currentTracks.groups) {
            if (g.type != type) continue
            for (i in 0 until g.length) {
                val ok = g.isTrackSupported(i)
                if (!ok && type != C.TRACK_TYPE_AUDIO) continue         // an audio track is listed even when this box can't play it, so it can be seen why there is no sound
                val f = g.getTrackFormat(i)
                val label = when (type) {
                    C.TRACK_TYPE_VIDEO -> "${f.width}×${f.height}" + (if (f.frameRate > 0) "  ${Math.round(f.frameRate)} fps" else "") + (if (f.bitrate > 0) "  ${f.bitrate / 1000} kb/s" else "")
                    C.TRACK_TYPE_AUDIO -> (f.label ?: f.language?.let { java.util.Locale(it).displayLanguage } ?: "Track ${out.size}") +
                        (if (f.channelCount > 0) "  ${f.channelCount} ch" else "") + (f.sampleMimeType?.substringAfter('/')?.let { "  $it" } ?: "") + (if (ok) "" else if (Ffmpeg.pkg == null) "  (no decoder; FFmpeg missing${if (Ffmpeg.seen.isNotEmpty()) ": " + Ffmpeg.seen.first() else ""})" else if (!Ffmpeg.available()) "  (no decoder; FFmpeg not loaded)" else "  (no decoder for this format)")
                    else -> f.label ?: f.language?.let { java.util.Locale(it).displayLanguage } ?: "Track ${out.size}"
                }
                out += MRow(label, ok && g.isTrackSelected(i)) {
                    if (!ok) pb.note = "This box has no decoder for ${f.sampleMimeType?.substringAfter('/') ?: "that"} audio"
                    else p.trackSelectionParameters = p.trackSelectionParameters.buildUpon()
                        .setTrackTypeDisabled(type, false)
                        .setOverrideForType(TrackSelectionOverride(g.mediaTrackGroup, i)).build()
                }
            }
        }
        return out
    }
    return when (tab) {
        0 -> tracks(C.TRACK_TYPE_VIDEO, "Auto")
        1 -> tracks(C.TRACK_TYPE_AUDIO, null) + MRow("Volume levelling: " + (NORMALISE_OPTS.firstOrNull { it.first == pb.levelMode }?.second ?: "Off") +
            (if (m.ui("passthrough", "off") != "off") "  (off while pass-through is on)" else "")) {
            pb.cycleLevel(); pb.note = "Volume levelling for this video only"
        }
        2 -> tracks(C.TRACK_TYPE_TEXT, "Off").let { if (it.size <= 1) emptyList() else it }
        3 -> listOf(MRow(if (pb.channel.key in m.favs) "Remove from favourites" else "Add to favourites") { m.toggleFav(pb.channel) })
        5 -> {
            val app = m.getApplication<android.app.Application>()
            fun open(pkg: String?) {
                val i = android.content.Intent(android.content.Intent.ACTION_VIEW).setDataAndType(android.net.Uri.parse(pb.channel.url), "video/*")
                    .putExtra("title", pb.channel.name).addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
                if (pkg != null) i.setPackage(pkg)
                try {
                    p.pause()
                    app.startActivity(if (pkg == null) android.content.Intent.createChooser(i, "Open in").addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK) else i)
                } catch (_: Exception) { pb.note = "No app can open that" }
            }
            listOf(MRow("Choose an app…") { open(null) },
                MRow("VLC") { open("org.videolan.vlc") },
                MRow("MX Player") { open("com.mxtech.videoplayer.ad") },
                MRow("Kodi") { open("org.xbmc.kodi") })
        }
        else -> {
            val v = p.videoFormat; val a = p.audioFormat
            fun codec(mime: String?): String = when (val s = mime?.substringAfter('/')?.lowercase().orEmpty()) {
                "avc" -> "H.264"; "hevc" -> "H.265"; "av01" -> "AV1"; "mpeg2" -> "MPEG-2"; "mp4a-latm" -> "aac"; "ac3" -> "ac3"; "eac3" -> "e-ac3"
                "vp9" -> "VP9"; else -> s
            }
            fun rate(bps: Int): String = if (bps >= 1_000_000) "%.1f Mb/s".format(java.util.Locale.US, bps / 1_000_000.0) else "${bps / 1000} kb/s"
            val dropped = try { p.videoDecoderCounters?.also { it.ensureUpdated() }?.droppedBufferCount ?: 0 } catch (_: Exception) { 0 }
            fun container(): String {
                val mime = (v?.containerMimeType ?: a?.containerMimeType).orEmpty().lowercase()
                val url = pb.channel.url.substringBefore('?').lowercase()
                return when {
                    mime == "video/mp2t" -> "MPEG-TS"; mime == "video/mp4" -> "MP4"; mime == "video/x-matroska" -> "Matroska (MKV)"; mime == "video/webm" -> "WebM"
                    mime.contains("mpegurl") -> "HLS"; mime.isNotEmpty() -> mime.substringAfter('/')
                    url.endsWith(".m3u8") -> "HLS"; url.endsWith(".ts") -> "MPEG-TS"; url.endsWith(".mkv") -> "Matroska (MKV)"; url.endsWith(".mp4") -> "MP4"
                    url.endsWith(".avi") -> "AVI"; else -> "unknown"
                }
            }
            val fpsKnown = v?.frameRate?.takeIf { it > 0 }?.let { Math.round(it) } ?: pb.fps.takeIf { it > 0 }
            val audioBps = a?.bitrate?.takeIf { it > 0 } ?: 0
            val videoBps = v?.bitrate?.takeIf { it > 0 }
            listOfNotNull(
                v?.let { MRow("Picture:   ${it.width} × ${it.height}") },
                v?.let { MRow("Video:   ${codec(it.sampleMimeType)}") },
                MRow("Frame rate:   " + (fpsKnown?.let { "$it fps" } ?: "measuring…")),
                MRow("Video bitrate:   " + (videoBps?.let { rate(it) } ?: if (pb.streamBps > 0) "about ${rate(maxOf(pb.streamBps - audioBps, 0))} (measured)" else "measuring…")),
                a?.let { MRow("Audio:   ${codec(it.sampleMimeType)}" +
                    (if (it.channelCount > 0) "  ·  " + when (it.channelCount) { 1 -> "mono"; 2 -> "stereo"; 6 -> "5.1"; 8 -> "7.1"; else -> "${it.channelCount} ch" } else "") +
                    (if (it.sampleRate > 0) "  ·  %.1f kHz".format(java.util.Locale.US, it.sampleRate / 1000.0) else "")) },
                a?.let { MRow("Audio bitrate:   " + if (audioBps > 0) rate(audioBps) else "not reported by the stream") },
                MRow("Container:   ${container()}"),
                if (pb.decoder.isNotEmpty()) MRow("Decoder:   ${pb.decoder} (${if (pb.decoderIsSoftware) "software" else "hardware"})") else null,
                MRow("Dropped frames:   $dropped"),
                MRow("Buffered:   ${mmss(p.bufferedPosition - p.currentPosition)} ahead"),
                MRow("Catch-up:   " + if (pb.channel.archiveDays > 0) "${pb.channel.archiveDays} days" else "none"),
            )
        }
    }
}

/** The subtitle size, height, colour and box from the settings (also run on every recomposition, so a change shows at once). */
private fun applySubs(sv: androidx.media3.ui.SubtitleView, m: AppModel, portrait: Boolean = false) {
    // The text is sized as a share of the view's height. Held upright on a phone the view is tall but the picture only as wide as the screen (16:9), so
    // the text would be far too big: size it by the picture's height instead, and sit it at the foot of the picture, not the foot of the screen.
    var k = 1f; var lift = 0f
    if (Th.touch && portrait) {
        val dm = sv.resources.displayMetrics
        if (dm.heightPixels > dm.widthPixels) { val vh = dm.widthPixels * 9f / 16f / dm.heightPixels; k = vh; lift = (1f - vh) / 2f }
    }
    sv.setFractionalTextSize(0.054f * k * (m.ui("subsize", "100").toFloatOrNull() ?: 100f) / 100f)
    sv.setBottomPaddingFraction(lift + when (m.ui("subpos", "low")) { "mid" -> 0.07f; "high" -> 0.12f; "higher" -> 0.18f; else -> 0.03f } * k)
    sv.setStyle(androidx.media3.ui.CaptionStyleCompat(SUBCOLOUR_HEX[m.ui("subcolour", "white")] ?: 0xFFFFFFFF.toInt(),
        if (m.ui("subbox", "off") == "on") 0xB0000000.toInt() else 0, 0, androidx.media3.ui.CaptionStyleCompat.EDGE_TYPE_OUTLINE, 0xFF000000.toInt(), null))
}

/** Draws the player's subtitles in our own view, every cue reduced to plain text, so styled (ASS/SSA) ones take the same size, height and colour as SubRip. */
private fun cueListener(sv: androidx.media3.ui.SubtitleView) = object : androidx.media3.common.Player.Listener {
    override fun onCues(cueGroup: androidx.media3.common.text.CueGroup) {
        sv.setCues(cueGroup.cues.map { q ->
            if (q.bitmap != null) q
            else androidx.media3.common.text.Cue.Builder().setText(q.text?.toString() ?: "")
                .setTextAlignment(android.text.Layout.Alignment.ALIGN_CENTER).build()
        })
    }
}
