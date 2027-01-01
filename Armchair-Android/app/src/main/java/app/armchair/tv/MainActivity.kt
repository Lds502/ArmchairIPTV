package app.armchair.tv

import androidx.compose.ui.graphics.toArgb
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.activity.viewModels
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.input.key.*
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.viewinterop.AndroidView
import androidx.media3.common.MediaItem
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.ui.PlayerView
import coil.compose.AsyncImage
import kotlinx.coroutines.delay
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

val Bg get() = Th.bg
val Accent get() = Th.accent

class MainActivity : ComponentActivity() {
    private val model: AppModel by viewModels()

    // A key held down repeats faster than a small box can redraw, so the presses pile up and the list keeps moving after the key is let go.
    // A repeat that arrives before the screen has been redrawn for the last one is dropped; the list then moves as fast as it can draw and stops when the key does.
    private var framePending = false
    private val frameDone = android.view.Choreographer.FrameCallback { framePending = false }

    override fun dispatchKeyEvent(event: android.view.KeyEvent): Boolean {
        if (event.action == android.view.KeyEvent.ACTION_DOWN) model.lastKeyAt = android.os.SystemClock.uptimeMillis()
        if (event.action == android.view.KeyEvent.ACTION_DOWN && event.repeatCount > 0 && model.playing == null) {
            when (event.keyCode) {
                android.view.KeyEvent.KEYCODE_DPAD_UP, android.view.KeyEvent.KEYCODE_DPAD_DOWN, android.view.KeyEvent.KEYCODE_DPAD_LEFT,
                android.view.KeyEvent.KEYCODE_DPAD_RIGHT -> {
                    if (framePending) return true
                    framePending = true
                    android.view.Choreographer.getInstance().postFrameCallback(frameDone)
                }
            }
        }
        if (event.action == android.view.KeyEvent.ACTION_DOWN && model.playing == null && model.ui("navsound", "on") == "on") {
            when (event.keyCode) {
                android.view.KeyEvent.KEYCODE_DPAD_UP, android.view.KeyEvent.KEYCODE_DPAD_DOWN, android.view.KeyEvent.KEYCODE_DPAD_LEFT,
                android.view.KeyEvent.KEYCODE_DPAD_RIGHT, android.view.KeyEvent.KEYCODE_DPAD_CENTER, android.view.KeyEvent.KEYCODE_ENTER,
                android.view.KeyEvent.KEYCODE_BACK -> UiSound.click(model.ui("navvol", "normal"))
            }
        }
        // coloured buttons and channel up/down on TV remotes: red = favourite, green = guide, yellow = last channel, blue = record
        val mapped = when (event.keyCode) {
            android.view.KeyEvent.KEYCODE_PROG_RED -> android.view.KeyEvent.KEYCODE_F
            android.view.KeyEvent.KEYCODE_PROG_GREEN -> android.view.KeyEvent.KEYCODE_E
            android.view.KeyEvent.KEYCODE_PROG_YELLOW -> android.view.KeyEvent.KEYCODE_L
            android.view.KeyEvent.KEYCODE_PROG_BLUE -> android.view.KeyEvent.KEYCODE_R
            android.view.KeyEvent.KEYCODE_CHANNEL_UP -> android.view.KeyEvent.KEYCODE_PAGE_UP
            android.view.KeyEvent.KEYCODE_CHANNEL_DOWN -> android.view.KeyEvent.KEYCODE_PAGE_DOWN
            else -> 0
        }
        if (mapped != 0) return super.dispatchKeyEvent(android.view.KeyEvent(event.downTime, event.eventTime, event.action, mapped, event.repeatCount, event.metaState))
        return super.dispatchKeyEvent(event)
    }

    /** Asks for access to the device's folders (needed to save recordings in one the user picks). */
    private fun requestStorage() {
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            try { startActivity(android.content.Intent(android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, android.net.Uri.parse("package:$packageName"))) }
            catch (_: Exception) {
                try { startActivity(android.content.Intent(android.provider.Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION)) }
                catch (_: Exception) { model.pickNote = "This device has no screen for file access, so a folder can't be chosen" }
            }
        } else androidx.core.app.ActivityCompat.requestPermissions(this, arrayOf(android.Manifest.permission.WRITE_EXTERNAL_STORAGE, android.Manifest.permission.READ_EXTERNAL_STORAGE), 41)
    }

    /** The launcher icon follows the theme (Settings > Appearance > App icon colour), changed when the app is left. */
    override fun onStop() { super.onStop(); updateIcon(); model.appLeft() }
    override fun onStart() { super.onStart(); model.appBack() }
    /** Leaving with Back would end a recording: the app stays open behind the home screen instead. */
    override fun finish() { if (model.recording.isEmpty() || !moveTaskToBack(true)) super.finish() }
    override fun onPause() { super.onPause(); updateIcon() }
    private fun updateIcon() {
        val pick = model.ui("appicon", "theme")
        val want = if (pick == "theme") iconColourFor(Th.accent) else pick
        Dbg.d("ArmchairIcon") { "pick=$pick accent=${Integer.toHexString(Th.accent.toArgb())} want=$want" }
        applyAppIcon(this, want)
    }

    override fun onTrimMemory(level: Int) { super.onTrimMemory(level); model.trimMemory(level) }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        Dbg.init(this)
        model.askStorage = { requestStorage() }
        // Posters and logos: a modest memory cache and 16-bit colour for opaque pictures, so a 1 GB Fire Stick is not squeezed.
        setImageLoader(this, Th.motionOn)
        // The desktop app's font (Noto Sans) is used when its files are in res/font; otherwise the system font.
        run {
            fun fontId(n: String) = resources.getIdentifier(n, "font", packageName)
            val reg = fontId("notosans_regular"); val bold = fontId("notosans_bold")
            if (reg != 0) Th.bundled = androidx.compose.ui.text.font.FontFamily(
                androidx.compose.ui.text.font.Font(reg, androidx.compose.ui.text.font.FontWeight.Normal),
                androidx.compose.ui.text.font.Font(if (bold != 0) bold else reg, androidx.compose.ui.text.font.FontWeight.Bold))
        }
        setContent {
            // Material's default body style forces a 24sp line height and letter-spacing; the desktop app uses neither
            MaterialTheme(colorScheme = darkColorScheme(primary = Accent, background = Bg, surface = Bg),
                typography = androidx.compose.material3.Typography(bodyLarge = androidx.compose.ui.text.TextStyle.Default)) {
              androidx.compose.material3.ProvideTextStyle(androidx.compose.ui.text.TextStyle(fontFamily = Th.fontFamily)) {
                Box(Modifier.fillMaxSize().background(Bg)) {
                    LaunchedEffect(Th.motionOn, Th.motionFull) { setImageLoader(this@MainActivity, Th.motionOn) }
                    // No screensaver (or sleep) while the app is open, on every screen (Settings > System turns that off). Whatever is playing,
                    // full screen or in the guide's preview, always keeps the screen on.
                    val keepOn = model.ui("keepon", "on") == "on" || model.playing != null || (model.previewActive && model.ui("preview", model.previewDefault) == "on")
                    val rootView = androidx.compose.ui.platform.LocalView.current
                    SideEffect { rootView.keepScreenOn = keepOn }   // artwork fades in with Animations on
                    // phones and tablets (or Settings > System > Interface): the touch layout, its own screens and the same player
                    if (Th.touch) { TouchRoot(model); if (model.importing) ImportScreen(model); if (model.updPhase.isNotEmpty()) UpdateDialog(model); return@Box }
                    // The full-screen player is composed in one fixed place, over the guide, so its picture can grow out of the preview tile and shrink back into it.
                    //  - Opening it: the guide stays underneath while the picture grows and fades the guide to black; then the guide is dropped (inPlayer).
                    //  - Back: model.exiting keeps the player up while the guide builds underneath; the picture shrinks into the tile, then finishExit() lets it go.
                    val playing = model.playing != null && !model.exiting
                    var inPlayer by remember { mutableStateOf(false) }
                    LaunchedEffect(playing, model.grown) {
                        if (!playing) inPlayer = false
                        else if (!Th.motionOn || model.tileRect == null) inPlayer = true
                        else inPlayer = model.grown      // the guide goes once the picture has finished growing over it
                    }
                    LaunchedEffect(playing, inPlayer) { model.inFull = playing && inPlayer }
                    // the launcher icon follows the theme: a moment after the accent or the icon setting changes (a reset included), not on every tap
                    LaunchedEffect(Th.accent, model.ui("appicon", "theme")) { kotlinx.coroutines.delay(1200); updateIcon() }
                    LaunchedEffect(model.settingsOpen) { if (!model.settingsOpen) model.settingsPage = "" }
                    LaunchedEffect(model.settingsOpen) { if (!model.settingsOpen && model.previewKept) { kotlinx.coroutines.delay(2500); if (model.previewKept) model.dropKeptPreview() } }
                    LaunchedEffect(model.exiting) { if (model.exiting) { kotlinx.coroutines.delay(3000); model.finishExit() } }      // safety: never stay half-way
                    val screenKey = when {
                        playing && inPlayer -> 0
                        model.setupOpen -> 1
                        model.playlistsOpen -> 2
                        model.favScreenOpen -> 3
                        model.settingsOpen -> 4
                        model.recOpen -> 5
                        model.loggedIn && model.searchOpen -> 6
                        model.loggedIn && model.infoItem != null -> 10
                        model.loggedIn && model.episodesFor != null -> 7
                        model.loggedIn -> 8
                        else -> 9
                    }
                    // each screen fades in as it opens (not under the player, and not on the way back from it: there the black scrim lifts instead)
                    key(screenKey) { FadeIn(enabled = screenKey != 0 && (model.playing == null || !model.exitGrow)) {
                    when {
                        screenKey == 0 -> {}
                        model.setupOpen -> SetupScreen(model)
                        model.playlistsOpen -> PlaylistsScreen(model)
                        model.favScreenOpen -> FavouritesScreen(model)
                        model.settingsOpen -> SettingsScreen(model)
                        model.recOpen -> RecordingsScreen(model)
                        model.loggedIn && model.searchOpen -> SearchScreen(model)
                        model.loggedIn && model.infoItem != null -> MovieInfoScreen(model)
                        model.loggedIn && model.episodesFor != null -> EpisodesScreen(model)
                        model.loggedIn -> TvScreen(model)
                        model.playlists.isEmpty() -> SetupScreen(model)
                        else -> ConnectScreen(model)
                    }
                    } }
                    if (model.resumeAsk != null && model.playing == null) ResumeMenu(model)
                    if (model.playing != null) PlayerScreen(model)
                    if (model.folderPick) FolderPickerScreen(model)
                    // the splash stays until the first channel list has arrived, or it has failed, or there is nothing to load
                    var booted by remember { mutableStateOf(false) }
                    if (model.loggedIn || model.error != null || (model.playlists.isEmpty() && !model.loading)) booted = true
                    // ...and stays a little longer, so the menus and lists behind it have built before it fades
                    var settled by remember { mutableStateOf(false) }
                    LaunchedEffect(booted) { if (booted) { kotlinx.coroutines.delay(1600); settled = true } }
                    Splash(booted && settled && !model.guideHold, model.error ?: if (model.guideHold) "Updating the TV guide…" else if (model.loading) "Getting things ready…" else "Starting…")
                    if (model.importing) ImportScreen(model)
                    if (model.updPhase.isNotEmpty()) UpdateDialog(model)
                }
              }
            }
        }
    }
}

/** A state, so every clock on screen redraws when the setting changes. */
var clock24 by mutableStateOf(true)
/** How many channels "All channels" holds, hidden groups left out. */
private fun shownAll(m: AppModel): Int = if (m.hidden.isEmpty()) m.channels.size else m.channels.count { it.group !in m.hidden }

private val hm24 = SimpleDateFormat("HH:mm", Locale.getDefault())
private val hm12 = SimpleDateFormat("h:mm a", Locale.getDefault())
fun clock(t: Long): String = (if (clock24) hm24 else hm12).format(Date(t))

/** OK plays. Holding OK, or Menu, adds or removes the favourite star. */
@Composable
fun ChannelRow(m: AppModel, c: Channel, initialFocus: Boolean, onInitialFocus: () -> Unit, onPlay: () -> Unit) {
    var focused by remember { mutableStateOf(false) }
    var longPressed by remember { mutableStateOf(false) }
    val fr = remember { FocusRequester() }
    if (initialFocus) LaunchedEffect(Unit) { fr.requestFocus(); onInitialFocus() }
    val (now, _) = m.nowNext(c)
    Row(
        Modifier.fillMaxWidth().padding(vertical = 2.dp)
            .focusRequester(fr)
            .background(if (focused) Accent else Color.Transparent)
            .onFocusChanged { focused = it.isFocused }
            .onPreviewKeyEvent { e ->
                val ok = e.key == Key.DirectionCenter || e.key == Key.Enter || e.key == Key.NumPadEnter
                if (e.type == KeyEventType.KeyDown && e.key == Key.Menu) { m.toggleFav(c); true }
                else if (e.type == KeyEventType.KeyDown && ok && e.nativeKeyEvent.repeatCount >= 1) {
                    if (e.nativeKeyEvent.repeatCount == 1) { m.toggleFav(c); longPressed = true }
                    true
                } else false
            }
            .clickable { if (longPressed) longPressed = false else onPlay() }
            .padding(horizontal = 10.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        if (c.logo != null) AsyncImage(model = c.logo, contentDescription = null, contentScale = ContentScale.Fit, modifier = Modifier.size(44.dp))
        else Spacer(Modifier.size(44.dp))
        if (c.num > 0) Text("${c.num}", color = Color(0xFF8A94A3), fontSize = 14.sp, maxLines = 1, modifier = Modifier.width(52.dp).padding(start = 10.dp))
        Column(Modifier.weight(1f).padding(start = 10.dp)) {
            Text(c.name, color = Color.White, fontSize = 20.sp, maxLines = 1)
            if (now != null) {
                Text("${clock(now.start)}  ${now.title}", color = Color(0xFFC3CAD4), fontSize = 14.sp, maxLines = 1)
                val frac = ((m.now - now.start).toFloat() / (now.stop - now.start).coerceAtLeast(1)).coerceIn(0f, 1f)
                Box(Modifier.fillMaxWidth().padding(top = 4.dp).height(3.dp).background(Color(0x33FFFFFF))) {
                    Box(Modifier.fillMaxWidth(frac).fillMaxHeight().background(if (focused) Color.White else Accent))
                }
            }
        }
        if (c.key in m.favs) Text(sym("\u2605"), color = Color(0xFFFFC107), fontSize = 20.sp, modifier = Modifier.padding(start = 8.dp))
    }
}

@Composable
fun FocusRow(text: String, selected: Boolean, modifier: Modifier = Modifier, count: String? = null, onClick: () -> Unit) {
    var focused by remember { mutableStateOf(false) }
    Row(
        modifier.fillMaxWidth().padding(vertical = 2.dp)
            .background(when { focused -> Accent; selected -> Color(0x33FFFFFF); else -> Color.Transparent })
            .onFocusChanged { focused = it.isFocused }
            .clickable(onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(text, color = Color.White, fontSize = 20.sp, maxLines = 1, modifier = Modifier.weight(1f))
        if (count != null) Text(count, color = if (focused) Color.White else Color(0xFF8A94A3), fontSize = 16.sp, modifier = Modifier.padding(start = 8.dp))
    }
}

/** Posters and logos: a modest memory cache and 16-bit colour for opaque pictures, so a 1 GB Fire Stick is not squeezed. */
private fun setImageLoader(ctx: android.content.Context, motion: Boolean) {
    coil.Coil.setImageLoader(
        coil.ImageLoader.Builder(ctx)
            .memoryCache { coil.memory.MemoryCache.Builder(ctx).maxSizePercent(if (Th.lowEnd) 0.09 else 0.12).build() }
            .allowRgb565(true)
            .crossfade(if (!motion) 0 else if (Th.motionFull) 400 else 150)
            .build()
    )
}
