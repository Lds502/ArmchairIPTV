package app.armchair.tv

import android.content.Context
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items as gridItems
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import coil.compose.AsyncImage
import kotlinx.coroutines.delay

/** True on a TV or a TV box (the device says so itself), where the remote layout is the right one. */
fun deviceIsTv(ctx: Context): Boolean {
    val um = ctx.getSystemService(Context.UI_MODE_SERVICE) as? android.app.UiModeManager
    return um?.currentModeType == android.content.res.Configuration.UI_MODE_TYPE_TELEVISION ||
        ctx.packageManager.hasSystemFeature("android.software.leanback")
}

internal fun Context.activity(): android.app.Activity? {
    var c: Context = this
    while (c is android.content.ContextWrapper) { if (c is android.app.Activity) return c; c = c.baseContext }
    return null
}

/** Over the video: tap shows or hides the controls, double-tap on the left or right seeks back or forward, and a swipe up or down changes
 *  the brightness (left half) or the volume (right half). */
@Composable
fun TouchGestures(pb: Playback, onTap: () -> Unit, onSeek: (Int) -> Unit) {
    val ctx = LocalContext.current
    val fs = LocalFs.current
    val audio = remember { ctx.getSystemService(Context.AUDIO_SERVICE) as android.media.AudioManager }
    var hint by remember { mutableStateOf("") }
    LaunchedEffect(hint) { if (hint.isNotEmpty()) { delay(900); hint = "" } }
    // the double-tap feedback: how far you have jumped so far, at the side you tapped
    var jump by remember { mutableIntStateOf(0) }
    LaunchedEffect(jump) { if (jump != 0) { delay(900); jump = 0 } }
    val step = (pb.skipMs / 1000L).toInt().coerceAtLeast(1)
    Box(Modifier.fillMaxSize()
        .pointerInput(pb) { detectTapGestures(onTap = { onTap() }, onDoubleTap = { o ->
            val d = if (o.x < size.width / 2f) -1 else 1
            jump = if (jump != 0 && (jump < 0) == (d < 0)) jump + d * step else d * step
            onSeek(d)
        }) }
        .pointerInput(pb) {
            var acc = 0f
            detectVerticalDragGestures(onDragStart = { acc = 0f }, onVerticalDrag = { c, dy ->
                c.consume(); acc += dy
                if (kotlin.math.abs(acc) > size.height / 14f) {
                    val up = acc < 0f; acc = 0f
                    if (c.position.x < size.width / 2f) {
                        val act = ctx.activity()
                        if (act != null) {
                            val lp = act.window.attributes
                            val b = ((if (lp.screenBrightness < 0f) 0.5f else lp.screenBrightness) + if (up) 0.1f else -0.1f).coerceIn(0.05f, 1f)
                            lp.screenBrightness = b; act.window.attributes = lp
                            hint = "Brightness ${(b * 100).toInt()}%"
                        }
                    } else {
                        audio.adjustStreamVolume(android.media.AudioManager.STREAM_MUSIC, if (up) android.media.AudioManager.ADJUST_RAISE else android.media.AudioManager.ADJUST_LOWER, 0)
                        val max = audio.getStreamMaxVolume(android.media.AudioManager.STREAM_MUSIC).coerceAtLeast(1)
                        hint = "Volume ${audio.getStreamVolume(android.media.AudioManager.STREAM_MUSIC) * 100 / max}%"
                    }
                }
            })
        }, contentAlignment = Alignment.Center) {
        if (jump != 0) Box(Modifier.fillMaxSize()) {
            Box(Modifier.align(if (jump < 0) Alignment.CenterStart else Alignment.CenterEnd).padding(horizontal = fs * 3f).clip(RoundedCornerShape(fs)).background(Color(0xAA000000)).padding(horizontal = fs * 1.2f, vertical = fs * 0.6f)) {
                Text((if (jump < 0) "\u00AB " else "") + "${kotlin.math.abs(jump)} s" + (if (jump > 0) " \u00BB" else ""), color = Color.White, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold)
            }
        }
        if (hint.isNotEmpty()) Box(Modifier.clip(RoundedCornerShape(fs)).background(Color(0xAA000000)).padding(horizontal = fs * 1.2f, vertical = fs * 0.6f)) {
            Text(hint, color = Color.White, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold)
        }
    }
}

/** The phone's own Cast / screen-mirroring panel, which sends what is on this screen to a Chromecast or a TV that supports it. */
internal fun openCast(ctx: Context) {
    for (a in listOf("android.settings.CAST_SETTINGS")) {
        try { ctx.startActivity(android.content.Intent(a).addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)); return } catch (_: Exception) {}
    }
    android.widget.Toast.makeText(ctx, "Open Cast or Smart View from your phone's quick settings", android.widget.Toast.LENGTH_LONG).show()
}

/** While [on]: the status and navigation bars are hidden (a swipe from the edge brings them back for a moment) and the picture goes under a camera notch. */
@Composable
internal fun ImmersiveWhilePlaying(on: Boolean) {
    val act = LocalContext.current.activity()
    DisposableEffect(on, act) {
        val w = act?.window
        val c = if (w != null) androidx.core.view.WindowCompat.getInsetsController(w, w.decorView) else null
        if (w != null && c != null && on) {
            c.systemBarsBehavior = androidx.core.view.WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            c.hide(androidx.core.view.WindowInsetsCompat.Type.systemBars())
            if (android.os.Build.VERSION.SDK_INT >= 28) w.attributes = w.attributes.also { it.layoutInDisplayCutoutMode = android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES }
        }
        onDispose {
            if (w != null && c != null && on) {
                c.show(androidx.core.view.WindowInsetsCompat.Type.systemBars())
                if (android.os.Build.VERSION.SDK_INT >= 28) w.attributes = w.attributes.also { it.layoutInDisplayCutoutMode = android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_DEFAULT }
            }
        }
    }
}

/** Everything on a phone or tablet: the app's screens with touch navigation, and the player. */
@Composable
fun TouchRoot(m: AppModel) {
    LaunchedEffect(m.playing != null) { m.inFull = m.playing != null }
    // text boxes (search, playlist set-up) must stay above the on-screen keyboard
    val act = LocalContext.current.activity()
    SideEffect { act?.window?.setSoftInputMode(android.view.WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE) }
    // the full-screen button may have locked the screen sideways or upright: let it turn freely again when playback ends
    val playingNow = m.playing != null
    DisposableEffect(playingNow) { onDispose { if (playingNow) act?.requestedOrientation = android.content.pm.ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED } }
    var booted by remember { mutableStateOf(false) }
    if (m.loggedIn || m.error != null || (m.playlists.isEmpty() && !m.loading)) booted = true
    var settled by remember { mutableStateOf(false) }
    LaunchedEffect(booted) { if (booted) { delay(1600); settled = true } }
    // Back closes whichever screen is open on top of the main one (Settings and the others handle their own pages)
    BackHandler(enabled = m.recOpen || m.favScreenOpen || m.playlistsOpen || m.searchOpen) {
        when { m.recOpen -> m.recOpen = false; m.favScreenOpen -> m.favScreenOpen = false; m.playlistsOpen -> m.playlistsOpen = false; else -> m.searchOpen = false }
    }
    Box(Modifier.fillMaxSize().background(Th.bg)) {
        when {
            m.setupOpen -> TouchSetupScreen(m)
            m.playlistsOpen -> PlaylistsScreen(m)
            m.favScreenOpen -> FavouritesScreen(m)
            m.settingsOpen -> SettingsScreen(m)
            m.recOpen -> RecordingsScreen(m)
            m.loggedIn && m.searchOpen -> TouchSearch(m)
            m.loggedIn && m.tGuide > 0 && m.infoItem == null && m.episodesFor == null -> TouchGuide(m)
            m.loggedIn && m.infoItem != null -> TouchFilm(m)
            m.loggedIn && m.episodesFor != null -> TouchEpisodes(m)
            m.loggedIn -> TouchMain(m)
            m.playlists.isEmpty() -> TouchSetupScreen(m)
            else -> ConnectScreen(m)
        }
        if (m.resumeAsk != null && m.playing == null) TouchResume(m)
        val cfg = LocalConfiguration.current
        ImmersiveWhilePlaying(m.playing != null && cfg.screenWidthDp > cfg.screenHeightDp)      // sideways: the picture takes the whole screen, bars and all
        if (m.playing != null) PlayerScreen(m)
        if (m.folderPick) FolderPickerScreen(m)
        Splash(booted && settled, m.error ?: if (m.loading) "Getting things ready…" else "Starting…")
    }
}

// ---------------------------------------------------------------------------------------------------------------- small parts

@Composable
internal fun Chip(label: String, on: Boolean, onClick: () -> Unit) {
    val fs = LocalFs.current
    Box(Modifier.height(fs * 2.8f).clip(RoundedCornerShape(50)).background(if (on) Th.accent else Th.surface).clickable { onClick() }.padding(horizontal = fs * 1.1f),
        contentAlignment = Alignment.Center) {
        Text(sym(label), color = if (on) Th.bg else Th.text, fontSize = fsp(0.95f), fontWeight = if (on) FontWeight.Bold else FontWeight.Normal, maxLines = 1)
    }
}

@Composable
internal fun TButton(label: String, primary: Boolean, modifier: Modifier = Modifier, onClick: () -> Unit) {
    val fs = LocalFs.current
    Box(modifier.height(fs * 3.2f).clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(if (primary) Th.accent else Th.surface).clickable { onClick() }.padding(horizontal = fs * 1.4f),
        contentAlignment = Alignment.Center) {
        Text(sym(label), color = if (primary) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold, maxLines = 1)
    }
}

/** A full-width back row at the top of a page. */
@Composable
internal fun BackRow(label: String, onBack: () -> Unit) {
    val fs = LocalFs.current
    Row(Modifier.fillMaxWidth().height(fs * 3.4f).clickable { onBack() }.padding(horizontal = fs), verticalAlignment = Alignment.CenterVertically) {
        Text("‹", color = Th.accent, fontSize = fsp(2.2f), fontWeight = FontWeight.Bold)
        Spacer(Modifier.width(fs * 0.7f))
        Text(label, color = Th.text, fontSize = fsp(1.05f), maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** The channel groups as the TV list has them (Favourites, All channels, your lists, then the provider's groups: by country or content when Settings says so). */
@Composable
internal fun liveEntries(m: AppModel): List<String?> {
    val groups = remember(m.channels, m.hidden, m.sortAz, m.openCode(m.group), m.group?.startsWith(AppModel.G_CODE) == true, m.expandedCode, m.ui("groupby", "off"), m.ui("sortby", "playlist"), m.ui("pins", "")) { m.groupEntries() }
    return remember(groups, m.favLists.map { it.name }, m.ui("recentrow", "off"), m.ui("favrow", "on")) {
        (if (m.ui("favrow", "on") != "off") listOf<String?>(AppModel.G_FAV) else emptyList()) + (if (m.ui("recentrow", "off") == "on") listOf<String?>(AppModel.G_RECENT) else emptyList()) + listOf<String?>(null) +
            m.favLists.drop(1).map { AppModel.G_LIST + it.name } + groups
    }
}

/** A group's name: [row] true for a line in the list (with the open / closed arrow on a country, and the groups inside one set in), false for a heading. */
internal fun liveLabel(m: AppModel, g: String?, row: Boolean): String = when {
    g == AppModel.G_FAV -> "\u2605 Favourites"
    g == AppModel.G_RECENT -> "Recently watched"
    g == null -> "All channels"
    g.startsWith(AppModel.G_LIST) -> "\u2605 " + g.removePrefix(AppModel.G_LIST)
    g.startsWith(AppModel.G_CODE) -> g.removePrefix(AppModel.G_CODE).let { c ->
        if (!row) Groups.label(c) else (if (c in m.pinned()) "\u2605 " else "") + (if (m.expandedCode == c) "\u25BE " else "\u25B8 ") + Groups.label(c) }
    else -> { val by = m.ui("groupby", "off"); if (row && by != "off" && m.openCode(g) != null) "     " + Groups.tailOf(g, by) else g }
}
internal fun liveCount(m: AppModel, g: String?): String = if (g != null && g.startsWith(AppModel.G_CODE)) "${m.groupCount(g.removePrefix(AppModel.G_CODE))}" else ""

/** The little pictures on the bottom bar, drawn here so no icon library is needed. */
@Composable
private fun NavIcon(id: String, c: Color, modifier: Modifier) {
    androidx.compose.foundation.Canvas(modifier) {
        val w = size.width; val h = size.height; val sw = w * 0.1f
        val st = androidx.compose.ui.graphics.drawscope.Stroke(sw, cap = androidx.compose.ui.graphics.StrokeCap.Round, join = androidx.compose.ui.graphics.StrokeJoin.Round)
        fun o(x: Float, y: Float) = androidx.compose.ui.geometry.Offset(x * w, y * h)
        fun sz(x: Float, y: Float) = androidx.compose.ui.geometry.Size(x * w, y * h)
        val cr = androidx.compose.ui.geometry.CornerRadius(w * 0.1f)
        when (id) {
            "home" -> drawPath(androidx.compose.ui.graphics.Path().apply {
                moveTo(w * 0.08f, h * 0.48f); lineTo(w * 0.5f, h * 0.1f); lineTo(w * 0.92f, h * 0.48f)
                moveTo(w * 0.2f, h * 0.42f); lineTo(w * 0.2f, h * 0.9f); lineTo(w * 0.8f, h * 0.9f); lineTo(w * 0.8f, h * 0.42f)
            }, c, style = st)
            "tv" -> {
                drawRoundRect(c, o(0.06f, 0.14f), sz(0.88f, 0.6f), cr, style = st)
                drawLine(c, o(0.3f, 0.92f), o(0.7f, 0.92f), sw, cap = androidx.compose.ui.graphics.StrokeCap.Round)
            }
            "guide" -> {
                drawRoundRect(c, o(0.06f, 0.12f), sz(0.88f, 0.76f), cr, style = st)
                drawLine(c, o(0.06f, 0.4f), o(0.94f, 0.4f), sw)
                drawLine(c, o(0.3f, 0.4f), o(0.3f, 0.88f), sw)
                drawLine(c, o(0.4f, 0.64f), o(0.84f, 0.64f), sw, cap = androidx.compose.ui.graphics.StrokeCap.Round)
            }
            "movies" -> {
                drawRoundRect(c, o(0.06f, 0.14f), sz(0.88f, 0.72f), cr, style = st)
                drawPath(androidx.compose.ui.graphics.Path().apply { moveTo(w * 0.42f, h * 0.34f); lineTo(w * 0.66f, h * 0.5f); lineTo(w * 0.42f, h * 0.66f); close() }, c)
            }
            "search" -> {
                drawCircle(c, w * 0.32f, o(0.42f, 0.42f), style = st)
                drawLine(c, o(0.66f, 0.66f), o(0.92f, 0.92f), sw, cap = androidx.compose.ui.graphics.StrokeCap.Round)
            }
            "recs" -> {
                drawCircle(c, w * 0.42f, o(0.5f, 0.5f), style = st)
                drawCircle(c, w * 0.18f, o(0.5f, 0.5f))
            }
            "settings" -> {
                for ((y, x) in listOf(0.2f to 0.68f, 0.5f to 0.32f, 0.8f to 0.6f)) {
                    drawLine(c, o(0.08f, y), o(0.92f, y), sw, cap = androidx.compose.ui.graphics.StrokeCap.Round)
                    drawCircle(c, w * 0.11f, o(x, y))
                }
            }
            else -> {   // shows: two cards, one behind the other
                drawRoundRect(c, o(0.2f, 0.08f), sz(0.74f, 0.56f), cr, style = st)
                drawRoundRect(c, o(0.06f, 0.32f), sz(0.74f, 0.56f), cr, style = st)
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------- the main screen

/** A bar across the top of a section: the menu button, the section's name (the group, on Live and Movies and Shows) and how many there are. */
@Composable
private fun TopBar(title: String, count: String, onMenu: (() -> Unit)?, settingsGo: () -> Unit, action: Pair<String, () -> Unit>? = null) {
    val fs = LocalFs.current
    Row(Modifier.fillMaxWidth().height(fs * 3.8f).background(Th.surface).then(if (onMenu != null) Modifier.clickable { onMenu() } else Modifier).padding(horizontal = fs),
        verticalAlignment = Alignment.CenterVertically) {
        if (onMenu != null) {
            Column(verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) { repeat(3) { Box(Modifier.width(fs * 1.6f).height(fs * 0.2f).background(Th.accent)) } }
            Spacer(Modifier.width(fs))
        }
        Text(sym(title), color = Th.text, fontSize = fsp(1.2f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
        if (count.isNotEmpty()) Text(count, color = Th.muted, fontSize = fsp(0.95f))
        val ctx = LocalContext.current
        if (action != null) Box(Modifier.padding(start = fs).height(fs * 2.6f).clip(RoundedCornerShape(50)).background(Th.accent).clickable { action.second() }.padding(horizontal = fs * 1.1f), contentAlignment = Alignment.Center) {
            Text(action.first, color = Th.bg, fontSize = fsp(0.95f), fontWeight = FontWeight.Bold, maxLines = 1)
        }
        Box(Modifier.padding(start = fs * 0.4f).size(fs * 3f).clip(RoundedCornerShape(50)).clickable { openCast(ctx) }, contentAlignment = Alignment.Center) { HudIcon("cast", Th.text, fs * 1.7f, false) }
        Box(Modifier.size(fs * 3f).clip(RoundedCornerShape(50)).clickable { settingsGo() }, contentAlignment = Alignment.Center) { HudIcon("cog", Th.text, fs * 1.7f, false) }
    }
}

/** The five places along the bottom (Home, TV, Guide, Movies, Shows); [active] is the one you are in. */
@Composable
internal fun BottomNav(active: String, onGo: (String) -> Unit) {
    val fs = LocalFs.current
    Row(Modifier.fillMaxWidth().height(fs * 4.6f).background(Th.surface)) {
        for ((id, label) in listOf("home" to "Home", "tv" to "TV", "guide" to "Guide", "movies" to "Movies", "shows" to "Shows")) {
            val on = active == id
            val col = if (on) Th.accent else Th.muted
            Column(Modifier.weight(1f).fillMaxHeight().clickable { onGo(id) }, horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.Center) {
                NavIcon(id, col, Modifier.size(fs * 1.7f))
                Text(label, color = col, fontSize = fsp(0.8f), fontWeight = if (on) FontWeight.Bold else FontWeight.Normal, maxLines = 1, modifier = Modifier.padding(top = fs * 0.15f))
            }
        }
    }
}

/** The flyout, like a phone's navigation drawer. On Home it is where to go; in TV, Movies and Shows it is only that section's groups. */
@Composable
private fun Flyout(m: AppModel, tab: String, groups: List<String>, counts: List<String>, groupSel: Int, onGroup: (Int) -> Unit, onNav: (String) -> Unit, modifier: Modifier) {
    val fs = LocalFs.current
    val nav = listOf("home" to "Home", "search" to "Search", "tv" to "TV", "movies" to "Movies", "shows" to "Shows")
    val more = listOf("recs" to "Recordings", "settings" to "Settings")
    val shape = RoundedCornerShape(fs * 1.6f)
    val tint = Th.accent.copy(alpha = 0.18f)
    LazyColumn(modifier.background(Th.surface), contentPadding = PaddingValues(horizontal = fs * 0.8f, vertical = fs * 0.8f), verticalArrangement = Arrangement.spacedBy(fs * 0.15f)) {
        item {
            Row(Modifier.padding(start = fs * 0.4f, top = fs * 0.4f, bottom = fs * 1.2f), verticalAlignment = Alignment.CenterVertically) {
                ArmchairLogo(fs * 2.6f)
                Spacer(Modifier.width(fs * 0.7f))
                Column {
                    Row { Text("Armchair", color = Th.text, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold); Text("IPTV", color = Th.accent, fontSize = fsp(1.3f)) }
                    if (tab != "home") Text(when (tab) { "tv" -> "Channel groups"; "movies" -> "Movie groups"; else -> "Show groups" }, color = Th.muted, fontSize = fsp(0.85f))
                }
            }
        }
        if (tab == "home") {
            items(nav) { (id, label) -> NavRow(id, label, id == tab, shape, tint) { onNav(id) } }
            item { Box(Modifier.fillMaxWidth().padding(vertical = fs * 0.6f).height(1.dp).background(Th.line)) }
            items(more) { (id, label) -> NavRow(id, label, false, shape, tint) { onNav(id) } }
        } else {
            items(groups.size) { i ->
                val on = i == groupSel
                val cnt = counts.getOrNull(i).orEmpty()
                Row(Modifier.fillMaxWidth().height(fs * 3.2f).clip(shape).background(if (on) tint else Color.Transparent)
                    .clickable { onGroup(i) }.padding(horizontal = fs * 1.1f), verticalAlignment = Alignment.CenterVertically) {
                    Text(sym(groups[i]), color = if (on) Th.accent else Th.text, fontSize = fsp(1.05f), fontWeight = if (on || cnt.isNotEmpty()) FontWeight.Bold else FontWeight.Normal,
                        maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                    if (cnt.isNotEmpty()) Text(cnt, color = Th.muted, fontSize = fsp(0.9f), modifier = Modifier.padding(start = fs * 0.4f))
                }
            }
        }
    }
}

@Composable
private fun NavRow(id: String, label: String, on: Boolean, shape: RoundedCornerShape, tint: Color, onClick: () -> Unit) {
    val fs = LocalFs.current
    val col = if (on) Th.accent else Th.text
    Row(Modifier.fillMaxWidth().height(fs * 3.6f).clip(shape).background(if (on) tint else Color.Transparent).clickable { onClick() }.padding(horizontal = fs * 1.1f), verticalAlignment = Alignment.CenterVertically) {
        NavIcon(id, col, Modifier.size(fs * 1.7f))
        Spacer(Modifier.width(fs * 1.1f))
        Text(label, color = col, fontSize = fsp(1.1f), fontWeight = if (on) FontWeight.Bold else FontWeight.Medium, maxLines = 1)
    }
}

/** A sheet that slides up from the bottom with a list to choose from (the usual phone way to pick one of several). */
@Composable
internal fun PickSheet(title: String, options: List<String>, selected: Int, onPick: (Int) -> Unit, onClose: () -> Unit) {
    val fs = LocalFs.current
    BackHandler { onClose() }
    val none = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }
    BoxWithConstraints(Modifier.fillMaxSize()) {
        Box(Modifier.fillMaxSize().background(Color(0x99000000)).clickable(indication = null, interactionSource = none) { onClose() })
        Column(Modifier.align(Alignment.BottomCenter).fillMaxWidth().heightIn(max = maxHeight * 0.7f).clip(RoundedCornerShape(topStart = fs * 1.4f, topEnd = fs * 1.4f)).background(Th.popup)
            .clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { }.padding(top = fs * 0.5f)) {
            Box(Modifier.align(Alignment.CenterHorizontally).width(fs * 3f).height(fs * 0.3f).clip(RoundedCornerShape(50)).background(Th.line))
            Text(title, color = Th.text, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold, modifier = Modifier.padding(start = fs * 1.4f, top = fs, bottom = fs * 0.4f))
            LazyColumn(Modifier.fillMaxWidth(), contentPadding = PaddingValues(bottom = fs)) {
                items(options.size) { i ->
                    Row(Modifier.fillMaxWidth().height(fs * 3.6f).clickable { onPick(i) }.padding(horizontal = fs * 1.4f), verticalAlignment = Alignment.CenterVertically) {
                        Box(Modifier.size(fs * 1.5f).clip(RoundedCornerShape(50)).border(2.dp, if (i == selected) Th.accent else Th.muted, RoundedCornerShape(50)), contentAlignment = Alignment.Center) {
                            if (i == selected) Box(Modifier.size(fs * 0.8f).clip(RoundedCornerShape(50)).background(Th.accent))
                        }
                        Spacer(Modifier.width(fs * 1.1f))
                        Text(sym(options[i]), color = if (i == selected) Th.accent else Th.text, fontSize = fsp(1.1f), fontWeight = if (i == selected) FontWeight.Bold else FontWeight.Normal, maxLines = 2, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
        }
    }
}


/** A poster's address for the screen: on a phone a smaller picture is enough, and it arrives sooner. */
@Composable
private fun poster(url: String): String = if (LocalConfiguration.current.screenWidthDp < 600) url.replace("/w342/", "/w185/") else url

/** Phones and tablets: a flyout from the left for everything (a panel that stays open on a tablet-sized window), over the section you are in. */
@Composable
private fun TouchMain(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val tab = m.tTab
    var open by remember { mutableStateOf(false) }
    LaunchedEffect(tab) {
        when (tab) {
            "home" -> { m.loadHome(); m.loadHomeRec() }
            "tv" -> m.section = "tv"
            "movies" -> { m.section = "movies"; m.openVod("movie") }
            "shows" -> { m.section = "shows"; m.openVod("series") }
        }
    }
    val shown = remember(m.channels, m.group, m.favLists, m.recents, m.query, m.hidden) { m.channelsFor(m.group, m.query) }
    val liveGroups = liveEntries(m)
    val groupNames: List<String>; val groupCounts: List<String>; val groupSel: Int
    when (tab) {
        "tv" -> { groupNames = liveGroups.map { liveLabel(m, it, true) }; groupCounts = liveGroups.map { liveCount(m, it) }; groupSel = liveGroups.indexOf(m.group).coerceAtLeast(0) }
        "movies", "shows" -> { groupNames = m.vodCats.map { it.name }; groupCounts = emptyList(); groupSel = m.vodCat }
        else -> { groupNames = emptyList(); groupCounts = emptyList(); groupSel = 0 }
    }
    /** True when the flyout should close: a country heading only opens or folds its groups. */
    fun pickGroup(i: Int): Boolean {
        if (tab != "tv") { m.selectVodCat(i); return true }
        val g = liveGroups.getOrNull(i)
        m.selectGroup(g)
        if (g != null && g.startsWith(AppModel.G_CODE)) { m.toggleCode(g.removePrefix(AppModel.G_CODE)); return false }
        return true
    }
    fun go(id: String, closeFlyout: Boolean) {
        when (id) {
            "search" -> m.searchOpen = true
            "settings" -> m.settingsOpen = true
            "recs" -> m.recOpen = true
            else -> m.tTab = id
        }
        if (closeFlyout) open = false
    }
    var sortOpen by remember { mutableStateOf(false) }
    BackHandler(enabled = tab != "home") { m.tTab = "home" }       // declared first, so the flyout's own Back (below) goes before it
    BackHandler(enabled = open) { open = false }
    BoxWithConstraints(Modifier.fillMaxSize().background(Th.bg)) {
        val wide = maxWidth >= 840.dp && maxHeight >= 500.dp   // a tablet; a phone turned sideways is wide but short, so it keeps the flyout closed
        val panelW = minOf(fs * 20f, maxWidth * 0.82f)
        val title = when (tab) { "tv" -> liveLabel(m, m.group, false); "movies", "shows" -> m.vodTitle.ifEmpty { if (tab == "movies") "Movies" else "Shows" }; else -> "Home" }
        val count = when (tab) { "tv" -> "${shown.size}"; "movies", "shows" -> if (m.vodItems.isEmpty()) "" else "${m.vodItems.size}"; else -> "" }
        Column(Modifier.fillMaxSize()) {
            Row(Modifier.weight(1f).fillMaxWidth()) {
                if (wide) Flyout(m, tab, groupNames, groupCounts, groupSel, { pickGroup(it) }, { go(it, false) }, Modifier.fillMaxHeight().width(panelW))
                Column(Modifier.weight(1f).fillMaxHeight().pointerInput(wide) { if (!wide) detectHorizontalDragGestures { _, dx -> if (dx > 24f) open = true } }) {
                    TopBar(title, count, if (wide) null else ({ open = true }), { m.settingsOpen = true }, if ((tab == "movies" || tab == "shows") && m.vodSortable) ("Sort" to { sortOpen = true }) else null)
                    Box(Modifier.weight(1f).fillMaxWidth()) {
                        when (tab) {
                            "tv" -> TouchLive(m, shown)
                            "movies", "shows" -> TouchVod(m, if (tab == "shows") "series" else "movie")
                            else -> TouchHome(m)
                        }
                    }
                }
            }
            // the five places, always at the bottom
            BottomNav(tab) { id -> if (id == "guide") m.tGuide = 1 else { m.tTab = id; open = false } }
        }
        if (sortOpen) PickSheet("Sort by", m.vodSortLabels, m.vodSortIndex, { m.setVodSortIndex(it); sortOpen = false }) { sortOpen = false }
        if (open && !wide) {
            Box(Modifier.fillMaxSize().background(Color(0x99000000)).clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { open = false })
            Flyout(m, tab, groupNames, groupCounts, groupSel, { if (pickGroup(it)) open = false }, { go(it, true) },
                Modifier.fillMaxHeight().width(panelW).pointerInput(Unit) { detectHorizontalDragGestures { _, dx -> if (dx < -24f) open = false } })
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------- Home

/** Artwork of what you were watching and what was added lately: tap a poster for its page. */
@Composable
private fun TouchHome(m: AppModel) {
    val fs = LocalFs.current
    val cont = remember(m.contM, m.contS, m.uiRev) { m.homeContinue() }
    val contChans = remember(m.recents, m.channels, m.uiRev) { m.homeChannels() }
    val movies = m.homeNew["movie"].orEmpty(); val shows = m.homeNew["series"].orEmpty()
    val recM = m.homeRec["movie"].orEmpty(); val recS = m.homeRec["series"].orEmpty()
    fun open(v: VodItem) { if (v.kind == "movie") m.openMovie(v) else m.openEpisodes(v) }
    @Composable
    fun row(title: String, list: List<VodItem>, empty: String? = null, chans: List<Channel> = emptyList()) {
        if (list.isEmpty() && chans.isEmpty() && empty == null) return
        Text(title, color = Th.text, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold, modifier = Modifier.padding(start = fs, top = fs * 1.2f, bottom = fs * 0.5f))
        if (list.isEmpty() && chans.isEmpty()) { Text(empty ?: "", color = Th.muted, fontSize = fsp(0.9f), modifier = Modifier.padding(horizontal = fs)); return }
        LazyRow(contentPadding = PaddingValues(horizontal = fs), horizontalArrangement = Arrangement.spacedBy(fs * 0.8f)) {
            items(list) { v ->
                LaunchedEffect(v.kind + v.id, m.imdbRev) { m.wantImdb(v) }      // IMDb's rating, when that is on
                Column(Modifier.width(fs * 9.35f).clickable { open(v) }) {
                    Box(Modifier.fillMaxWidth().aspectRatio(2f / 3f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(Th.field)) {
                        if (v.icon.isNotBlank()) AsyncImage(poster(v.icon), null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                        val r = m.rated(v).toDoubleOrNull()
                        if (r != null && r > 0) Box(Modifier.align(Alignment.BottomStart).padding(fs * 0.3f).clip(RoundedCornerShape(fs * 0.3f)).background(Color(0xCC000000)).padding(horizontal = fs * 0.4f, vertical = fs * 0.1f)) {
                            Text(sym("\u2605 ${m.rated(v)}"), color = Th.star, fontSize = fsp(0.75f), fontWeight = FontWeight.Bold)
                        }
                    }
                    Text(m.vodName(v.name), color = Th.text, fontSize = fsp(0.85f), maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = fs * 0.3f))
                }
            }
            items(chans) { c ->
                Column(Modifier.width(fs * 9.35f).clickable { m.playFrom(c, chans) }) {
                    Box(Modifier.fillMaxWidth().aspectRatio(2f / 3f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(Th.surface), contentAlignment = Alignment.Center) {
                        if (c.logo != null) AsyncImage(c.logo, null, contentScale = ContentScale.Fit, modifier = Modifier.fillMaxSize().padding(fs * 1.2f))
                        Box(Modifier.align(Alignment.BottomStart).padding(fs * 0.3f).clip(RoundedCornerShape(fs * 0.3f)).background(Th.accent).padding(horizontal = fs * 0.4f, vertical = fs * 0.1f)) {
                            Text("LIVE", color = Th.bg, fontSize = fsp(0.7f), fontWeight = FontWeight.Bold)
                        }
                    }
                    Text(c.name, color = Th.text, fontSize = fsp(0.85f), maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = fs * 0.3f))
                }
            }
        }
    }
    Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(bottom = fs * 2f)) {
        row("Continue watching: TV", emptyList(), null, contChans)
        row("Continue watching: Movies & shows", cont)
        // (an empty row says why: how many more to watch, or that it is off)
        val recOn = m.ui("recommend", "on") == "on" && !m.isPrivate
        row("Recommended films", recM, if (recOn) m.homeRecText("movie") else null)
        row("Recommended shows", recS, if (recOn) m.homeRecText("series") else null)
        row("Recently added films", movies, if (m.homeBusy) "Loading what's new…" else "Nothing found yet")
        row("Recently added shows", shows, if (m.homeBusy) "Loading what's new…" else "Nothing found yet")
    }
}

// ---------------------------------------------------------------------------------------------------------------- Live

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun TouchLive(m: AppModel, shown: List<Channel>) {
    val fs = LocalFs.current
    if (shown.isEmpty()) Text(if (m.loading) "Loading channels…" else "No channels here", color = Th.muted, fontSize = fsp(1.1f), modifier = Modifier.padding(fs))
    LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(horizontal = fs, vertical = fs * 0.6f), verticalArrangement = Arrangement.spacedBy(fs * 0.4f)) {
        items(shown) { c ->
            val p = m.epg?.now(c, m.now)
            Row(Modifier.fillMaxWidth().height(fs * 4.2f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(Th.surface)
                .combinedClickable(onClick = { m.playFrom(c, shown) }, onLongClick = { m.toggleFav(c) }).padding(horizontal = fs * 0.8f),
                verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(fs * 2.9f).clip(RoundedCornerShape(fs * 0.4f)).background(Th.field), contentAlignment = Alignment.Center) {
                    if (c.logo != null) AsyncImage(c.logo, null, contentScale = ContentScale.Fit, modifier = Modifier.fillMaxSize().padding(fs * 0.2f))
                }
                Column(Modifier.weight(1f).padding(start = fs * 0.9f)) {
                    Text((if (c.num > 0) "${c.num}   " else "") + c.name, color = Th.text, fontSize = fsp(1.05f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    if (p != null) {
                        Text(p.title, color = Th.muted, fontSize = fsp(0.85f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                        val f = ((m.now - p.start).toFloat() / (p.stop - p.start).coerceAtLeast(1L)).coerceIn(0f, 1f)
                        Box(Modifier.padding(top = fs * 0.2f).fillMaxWidth().height(fs * 0.18f).background(Th.field)) { Box(Modifier.fillMaxWidth(f).fillMaxHeight().background(Th.accent)) }
                    }
                }
                if (c.key in m.favs) Text(sym("\u2605"), color = Th.star, fontSize = fsp(1.2f))
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------- Movies and Shows

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun TouchVod(m: AppModel, kind: String) {
    val fs = LocalFs.current
    Column(Modifier.fillMaxSize()) {
        if (m.vodItems.isEmpty()) Text(if (m.vodBusy) "Loading…" else m.vodMsg, color = Th.muted, fontSize = fsp(1.1f), modifier = Modifier.padding(fs))
        LazyVerticalGrid(GridCells.Adaptive(fs * 8.25f), Modifier.fillMaxSize(), contentPadding = PaddingValues(fs), horizontalArrangement = Arrangement.spacedBy(fs * 0.8f), verticalArrangement = Arrangement.spacedBy(fs * 0.8f)) {
            gridItems(m.vodItems) { v ->
                LaunchedEffect(v.kind + v.id, m.imdbRev) { m.wantImdb(v) }      // IMDb's rating, when that is on
                Column(Modifier.combinedClickable(onClick = { if (kind == "movie") m.openMovie(v) else m.openEpisodes(v) }, onLongClick = { m.toggleVodFav(v) })) {
                    Box(Modifier.fillMaxWidth().aspectRatio(2f / 3f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(Th.field)) {
                        if (v.icon.isNotBlank()) AsyncImage(poster(v.icon), null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                        val r = m.rated(v).toDoubleOrNull()
                        if (r != null && r > 0) Box(Modifier.align(Alignment.BottomStart).padding(fs * 0.3f).clip(RoundedCornerShape(fs * 0.3f)).background(Color(0xCC000000)).padding(horizontal = fs * 0.4f, vertical = fs * 0.1f)) {
                            Text(sym("\u2605 ${m.rated(v)}"), color = Th.star, fontSize = fsp(0.75f), fontWeight = FontWeight.Bold)
                        }
                    }
                    Text(m.vodName(v.name), color = Th.text, fontSize = fsp(0.85f), maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = fs * 0.3f))
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------- a film

@Composable
private fun TouchFilm(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val item = m.infoItem ?: return@WithFs
    BackHandler { m.infoItem = null }
    var d by remember(item.id) { mutableStateOf(item) }
    LaunchedEffect(item.id) { d = try { m.detailFor(item) } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { item } }
    val trailer = m.trailerFor(item.name, d.year.ifEmpty { item.year }, d.trailer)
    BoxWithConstraints(Modifier.fillMaxSize().background(Th.bg)) {
        val wide = maxWidth >= 600.dp
        val posterW = if (wide) minOf(maxWidth * 0.275f, fs * 15.4f) else minOf(maxWidth * 0.6f, fs * 16f)
        val poster: @Composable () -> Unit = {
            Box(Modifier.width(posterW).aspectRatio(2f / 3f).clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(Th.field)) {
                val img = d.icon.ifBlank { item.icon }
                if (img.isNotBlank()) AsyncImage(img, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
            }
        }
        val heading: @Composable () -> Unit = { TitleWithRating(m.vodName(item.name), d.rating.ifEmpty { m.rated(item) }, 1.7f) }
        val facts: @Composable () -> Unit = {
            Row(horizontalArrangement = Arrangement.spacedBy(fs * 0.6f)) {
                TButton("▸ Play", true) { m.playMovie(item) }
                if (trailer.isNotEmpty()) TButton("▸ Watch trailer", false) { m.openTrailer(trailer) }
                TButton(if (m.vodFavM.any { it.substringBefore('\u001e') == item.id }) "★ Favourite" else "☆ Favourite", false) { m.toggleVodFav(item) }
            }
            if (m.trailerError.isNotBlank()) Text(m.trailerError, color = Th.warn, fontSize = fsp(0.9f), modifier = Modifier.padding(top = fs * 0.5f))
            Spacer(Modifier.height(fs * 0.9f))
            InfoGrid(listOf("Runtime" to d.duration, "Released" to d.released.ifEmpty { d.year.ifEmpty { item.year } }, "Original title" to d.original, "Genre" to d.genre,
                "Country" to d.country, "Age rating" to d.age, "Director" to d.director, "Cast" to d.cast, "Added" to d.added) +
                (if (d.fileRows.size > 1) d.fileRows else emptyList()), cols = 1, labelW = 7.5f)      // the file's facts (container, bitrate...) in the same table
            val plot = d.plot.ifEmpty { item.plot }
            if (plot.isNotBlank()) { Spacer(Modifier.height(fs)); Text(plot, color = Th.text2, fontSize = fsp(0.95f)) }
        }
        Column(Modifier.fillMaxSize()) {
            BackRow("Back") { m.infoItem = null }
            if (wide) Row(Modifier.fillMaxSize().padding(horizontal = fs * 1.5f), horizontalArrangement = Arrangement.spacedBy(fs * 1.5f)) {
                Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) { heading(); Spacer(Modifier.height(fs * 0.8f)); facts() }
                poster()
            } else Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = fs)) {
                heading()
                Spacer(Modifier.height(fs * 0.8f))
                Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) { poster() }
                Spacer(Modifier.height(fs))
                facts()
                Spacer(Modifier.height(fs * 2f))
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------- a show

@Composable
private fun TouchEpisodes(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val show = m.episodesFor ?: return@WithFs
    BackHandler { m.episodesFor = null }
    val list = m.episodes
    val seasons = remember(list) { list.map { it.season }.distinct().sorted() }
    var season by remember(list) { mutableStateOf<Int?>(null) }
    LaunchedEffect(list) {
        if (list.isEmpty()) return@LaunchedEffect
        val last = list.firstOrNull { it.id == m.lastEpisodeOf(show.id) }
        season = last?.season ?: seasons.first()
    }
    val trailer = remember(list, m.uiRev) { if (list.isEmpty()) "" else m.trailerFor(show.name, show.year, Vod.trailers[show.id].orEmpty()) }
    val eps = remember(list, season) { list.filter { it.season == season } }
    // tapping an episode opens its own page (like a film's); Back from there returns to the list
    var open by remember(show.id) { mutableStateOf<Episode?>(null) }
    BackHandler(open != null) { open = null }
    open?.let { e -> TouchEpisode(m, show, e) { open = null }; return@WithFs }
    Column(Modifier.fillMaxSize().background(Th.bg)) {
        BackRow("Back") { m.episodesFor = null }
        TitleWithRating(m.vodName(show.name), m.rated(show), 1.7f, Modifier.padding(horizontal = fs))
        if (list.isEmpty()) Text(if (m.epsBusy) "Loading episodes…" else m.epsMsg.ifEmpty { "No episodes found" }, color = Th.muted, fontSize = fsp(1.1f), modifier = Modifier.padding(fs))
        LazyRow(Modifier.fillMaxWidth().padding(vertical = fs * 0.6f), contentPadding = PaddingValues(horizontal = fs), horizontalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
            items(seasons) { n -> Chip(if (n == 0) "Specials" else "Season $n", season == n) { season = n } }
            if (trailer.isNotEmpty()) item { Chip("▸ Watch trailer", false) { m.openTrailer(trailer) } }
        }
        if (m.trailerError.isNotBlank()) Text(m.trailerError, color = Th.warn, fontSize = fsp(0.9f), modifier = Modifier.padding(horizontal = fs))
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(horizontal = fs, vertical = fs * 0.3f), verticalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
            items(eps, key = { it.id }) { e ->
                val pg = m.progress("vod:${e.id}")
                val seen = pg == null && m.watched("vod:${e.id}")
                val t = m.episodeTitle(show, e)
                Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(Th.surface).clickable { open = e }.padding(fs * 0.6f)) {
                    Box(Modifier.width(fs * 7.7f).aspectRatio(16f / 9f).clip(RoundedCornerShape(fs * Th.cr * 0.3f)).background(Th.field), contentAlignment = Alignment.Center) {
                        Text("${e.num}", color = Th.faint, fontSize = fsp(1.4f), fontWeight = FontWeight.Bold)
                        if (e.icon.isNotBlank()) AsyncImage(e.icon, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                    }
                    Column(Modifier.weight(1f).padding(start = fs * 0.8f)) {
                        Text("Episode ${e.num}" + if (t.isNotEmpty()) " - $t" else "", color = Th.text, fontSize = fsp(1.05f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
                        if (pg != null) Text("Stopped at " + Recorder.clock(pg.first), color = Th.accent, fontSize = fsp(0.8f))
                        if (e.plot.isNotBlank()) Text(e.plot, color = Th.muted, fontSize = fsp(0.85f), maxLines = 3, overflow = TextOverflow.Ellipsis)
                    }
                    if (seen) Text(sym("✓"), color = Th.accent, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold)
                }
            }
        }
    }
}

/** One episode, on a page of its own: the picture, Play, and everything the provider says about it. */
@Composable
private fun TouchEpisode(m: AppModel, show: VodItem, e: Episode, back: () -> Unit) {
    val fs = LocalFs.current
    val t = m.episodeTitle(show, e)
    val pg = m.progress("vod:${e.id}")
    val img = e.big.ifBlank { e.icon }
    // the episode's own description if it has one, else the series': TMDB's when that is on, otherwise the provider's (what the TV screen does)
    var series by remember(show.id) { mutableStateOf(show.plot) }
    LaunchedEffect(show.id) { try { m.detailFor(show).plot.takeIf { it.isNotBlank() }?.let { series = it } } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) {} }
    val plot = e.plot.ifBlank { series.ifBlank { Vod.plots[show.id].orEmpty() } }   // the episode's, else the show's (TMDB's, or the provider's when the list left it out)
    Column(Modifier.fillMaxSize().background(Th.bg)) {
        BackRow("Back") { back() }
        Column(Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(horizontal = fs)) {
            Text(m.vodName(show.name), color = Th.muted, fontSize = fsp(0.95f), maxLines = 1, overflow = TextOverflow.Ellipsis)
            TitleWithRating((if (e.season == 0) "Specials" else "Season ${e.season}") + ", Episode ${e.num}" + if (t.isNotEmpty()) " - $t" else "", "", 1.5f)
            Spacer(Modifier.height(fs * 0.8f))
            Box(Modifier.fillMaxWidth().widthIn(max = fs * 40f).align(Alignment.CenterHorizontally).aspectRatio(16f / 9f).clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(Th.field)) {
                if (img.isNotBlank()) AsyncImage(img, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
            }
            Spacer(Modifier.height(fs * 0.9f))
            // Play asks "Continue from 44:44 / Play from the beginning" when you stopped part-way, as everywhere else
            Row(horizontalArrangement = Arrangement.spacedBy(fs * 0.6f)) { TButton("\u25B8 Play", true) { m.playEpisodeAsk(show, e) } }
            if (pg != null) Text("Stopped at " + Recorder.clock(pg.first), color = Th.accent, fontSize = fsp(0.85f), modifier = Modifier.padding(top = fs * 0.5f))
            Spacer(Modifier.height(fs * 0.9f))
            // one table, as on a film's page: runtime and air date, then the file's facts
            val file = e.fileRows.ifEmpty { listOfNotNull(e.ext.takeIf { it.isNotBlank() }?.let { "Container" to it.uppercase() }) }
            InfoGrid(listOf("Runtime" to e.dur, "Aired" to e.air) + file, cols = 1, labelW = 7.5f)
            if (plot.isNotBlank()) { Spacer(Modifier.height(fs)); Text(plot, color = Th.text2, fontSize = fsp(0.95f)) }
            Spacer(Modifier.height(fs * 2f))
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------- Continue / from the beginning

/** The same question as on the TV, as a sheet from the bottom: tap outside to cancel. */
@Composable
private fun TouchResume(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val ask = m.resumeAsk ?: return@WithFs
    BackHandler { m.resumeAsk = null }
    Box(Modifier.fillMaxSize().background(Color(0x99000000)).clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { m.resumeAsk = null },
        contentAlignment = Alignment.BottomCenter) {
        Column(Modifier.fillMaxWidth().widthIn(max = fs * 40f).clip(RoundedCornerShape(topStart = fs * 1.2f, topEnd = fs * 1.2f)).background(Th.surface)
            .clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) {}.padding(fs * 1.2f),
            verticalArrangement = Arrangement.spacedBy(fs * 0.6f)) {
            Text(ask.title, color = Th.text, fontSize = fsp(1.2f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
            TButton("Continue from " + Recorder.clock(ask.pos), true, Modifier.fillMaxWidth()) { m.resumeAsk = null; ask.play(false) }
            TButton("Play from the beginning", false, Modifier.fillMaxWidth()) { m.resumeAsk = null; ask.play(true) }
            TButton("Cancel", false, Modifier.fillMaxWidth()) { m.resumeAsk = null }
        }
    }
}
