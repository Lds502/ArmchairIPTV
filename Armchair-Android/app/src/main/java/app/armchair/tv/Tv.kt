@file:OptIn(androidx.compose.foundation.ExperimentalFoundationApi::class)
package app.armchair.tv

import androidx.compose.ui.layout.boundsInRoot
import androidx.compose.ui.layout.layout
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.focusable
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.foundation.basicMarquee
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.*
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import coil.compose.AsyncImage
import coil.imageLoader
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.text.drawText
import androidx.core.graphics.drawable.toBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.foundation.Image
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** How much time the guide shows: 2.5 hours, or 1.5 on a small box (Settings > Layout > Guide length). Set at the top of TvBody. */
private var SPAN = 9_000_000L
private const val HALF = 1_800_000L
private fun half(t: Long) = t - t % HALF

class Blk(val start: Long, val stop: Long, val title: String, val desc: String, val gap: Boolean)

fun blocksFor(epg: EpgIndex?, c: Channel, from: Long, to: Long): List<Blk> {
    val out = ArrayList<Blk>()
    var t = from
    val l = epg?.list(c).orEmpty()
    var sorted = true
    for (i in 1 until l.size) if (l[i].start < l[i - 1].start) { sorted = false; break }
    for (p in if (sorted) l else l.sortedBy { it.start }) {
        if (p.stop <= t) continue
        if (p.start >= to) break
        if (p.start > t) out += Blk(t, p.start, "No information", "", true)
        val s = maxOf(p.start, t)
        out += Blk(s, p.stop, p.title, p.desc, false)
        t = p.stop
    }
    if (t < to) out += Blk(t, to, "No information", "", true)
    return out
}

private fun blockAt(b: List<Blk>, t: Long) = b.indexOfFirst { it.start <= t && t < it.stop }

private val dayFmt = SimpleDateFormat("EEE, d MMM, ", Locale.getDefault())

@Composable
fun TvScreen(m: AppModel) = WithFs { TvBody(m) }

@Composable
private fun GroupList(m: AppModel, glabels: List<String>, entries: List<String?>, gcur: Int, vod: Boolean, H: androidx.compose.ui.unit.Dp) {
    val fs = LocalFs.current
    val gs = rememberLazyListState()
    val curS = androidx.compose.runtime.rememberUpdatedState(gcur)
    LaunchedEffect(gcur) {
        val vis = gs.layoutInfo.visibleItemsInfo
        if (vis.isEmpty() || gcur < vis.first().index) gs.scrollToItem(gcur)
        else if (gcur > vis.last().index - 1) gs.scrollToItem((gcur - vis.size + 2).coerceAtLeast(0))
    }
    LazyColumn(Modifier.offset(fs * 0.5f, fs).width(fs * 13.2f).height(H - fs * 2f), state = gs) {
        itemsIndexed(glabels) { i, g ->
            // only the two rows that gain or lose the highlight redraw on a step, not every visible one
            val cur by remember(i) { androidx.compose.runtime.derivedStateOf { i == curS.value } }
            val strong = cur && m.level == 1
            Box(Modifier.fillMaxWidth().height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.4f))
                .background(if (!cur) Color.Transparent else if (strong) Th.accent else Th.surface),
                contentAlignment = Alignment.CenterStart) {
                // a country group: its name in bold, and how many channels at the right edge
                val code = !vod && entries.getOrNull(i)?.startsWith(AppModel.G_CODE) == true
                Row(Modifier.fillMaxWidth().padding(start = fs, end = fs * 0.7f), verticalAlignment = Alignment.CenterVertically) {
                    Text(remember(g) { sym(g) }, color = if (strong) Th.bg else Th.text, fontSize = fsp(1.1f), maxLines = 1,
                        fontWeight = if (code) FontWeight.Bold else FontWeight.Normal,
                        overflow = if (cur && Th.motionFull) TextOverflow.Clip else TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f).then(if (cur && Th.motionFull) Modifier.basicMarquee(iterations = Int.MAX_VALUE, initialDelayMillis = 900, delayMillis = 0, velocity = 45.dp) else Modifier))   // the chosen group's name scrolls if it is cut off
                    if (code) Text("${m.groupCount(entries[i]!!.removePrefix(AppModel.G_CODE))}", color = if (strong) Th.bg else Th.muted, fontSize = fsp(0.95f), maxLines = 1,
                        modifier = Modifier.padding(start = fs * 0.4f))
                }
            }
        }
    }
}

@Composable
private fun TvBody(m: AppModel) {
    val fs = LocalFs.current
    SPAN = when (m.ui("guidespan", "auto")) { "short" -> 5_400_000L; "long" -> 9_000_000L; else -> if (Th.lowEnd) 5_400_000L else 9_000_000L }
    val shown = remember(m.channels, m.group, m.favLists, m.recents, m.query, m.hidden) { m.channelsFor(m.group, m.query) }
    // the open country matters to this list, not which group inside it is chosen: moving up and down a country does not rebuild it
    val groups = remember(m.channels, m.hidden, m.sortAz, m.openCode(m.group), m.group?.startsWith(AppModel.G_CODE) == true, m.expandedCode, m.ui("groupby", "off"), m.ui("sortby", "playlist"), m.ui("pins", "")) { m.groupEntries() }
    val entries = remember(groups, m.favLists.map { it.name }, m.ui("recentrow", "off"), m.ui("favrow", "on")) { (if (m.ui("favrow", "on") != "off") listOf<String?>(AppModel.G_FAV) else emptyList()) + (if (m.ui("recentrow", "off") == "on") listOf<String?>(AppModel.G_RECENT) else emptyList()) + listOf<String?>(null) + m.favLists.drop(1).map { AppModel.G_LIST + it.name } + groups }
    fun label(g: String?): String = when {
        g == AppModel.G_FAV -> "★ Favourites"; g == AppModel.G_RECENT -> "Recently watched"; g == null -> "All channels"
        g.startsWith(AppModel.G_LIST) -> "\u2605 " + g.removePrefix(AppModel.G_LIST)
        g.startsWith(AppModel.G_CODE) -> g.removePrefix(AppModel.G_CODE).let { c ->
            (if (c in m.pinned()) "★ " else "") + (if (m.expandedCode == c) "▾ " else "▸ ") + Groups.label(c) }
        else -> { val by = m.ui("groupby", "off"); if (by != "off" && m.openCode(g) != null) "     " + Groups.tailOf(g, by) else g }
    }
    fun countOf(g: String?): String = if (g != null && g.startsWith(AppModel.G_CODE)) "${m.groupCount(g.removePrefix(AppModel.G_CODE))}" else ""
    val gIdx = entries.indexOf(m.group).coerceAtLeast(0)
    val listMode = Th.styleId == "list"
    var day by remember { mutableIntStateOf(0) }
    var dayFocus by remember { mutableStateOf(false) }
    val now0 = remember { half(System.currentTimeMillis()) }
    val base = if (day == 0) now0 else java.util.Calendar.getInstance().apply {
        timeInMillis = now0; add(java.util.Calendar.DAY_OF_YEAR, day); set(java.util.Calendar.HOUR_OF_DAY, 19); set(java.util.Calendar.MINUTE, 0)
        set(java.util.Calendar.SECOND, 0); set(java.util.Calendar.MILLISECOND, 0) }.timeInMillis
    var winStart by remember { mutableLongStateOf(half(System.currentTimeMillis())) }
    fun dayStartMs(n: Int): Long = java.util.Calendar.getInstance().apply { timeInMillis = System.currentTimeMillis(); add(java.util.Calendar.DAY_OF_YEAR, n)
        set(java.util.Calendar.HOUR_OF_DAY, 0); set(java.util.Calendar.MINUTE, 0); set(java.util.Calendar.SECOND, 0); set(java.util.Calendar.MILLISECOND, 0) }.timeInMillis
    fun minDay() = -(shown.getOrNull(m.row)?.archiveDays ?: 0).coerceAtMost(14)
    /** Where the guide's window starts when it shows "now": the half hour the selected channel's current programme began in, so the whole of it is on
     *  screen and the line for now sits where it is in it (a window from the half hour before now cuts it short and it looks barely begun). */
    fun nowStart(): Long {
        val began = shown.getOrNull(m.row)?.let { m.epg?.now(it, m.now)?.start } ?: return half(m.now)
        return half(maxOf(began, m.now - SPAN / 2))
    }
    fun dayName(n: Int) = when (n) { 0 -> "Today"; 1 -> "Tomorrow"; -1 -> "Yesterday"; else -> java.text.SimpleDateFormat("EEEE", java.util.Locale.getDefault()).format(Date(dayStartMs(n))) }
    /** Jump to day [n]: back to now for today, otherwise evening (19:00) unless coming over from the neighbouring day's edge. */
    fun setDay(n0: Int, from: String = "") {
        val n = n0.coerceIn(minDay(), 6); day = n
        if (n == 0) { m.cursor = m.now; winStart = nowStart(); return }
        val c = when (from) { "start" -> dayStartMs(n); "end" -> dayStartMs(n + 1) - HALF; else -> dayStartMs(n) + 19 * 3_600_000L }
        m.cursor = c; winStart = half(c) - (if (from == "end") 3 * HALF else 0L)
    }
    val tv = m.section == "tv"
    val vod = m.section == "movies" || m.section == "shows"
    val vodKindNow = if (m.section == "shows") "series" else "movie"
    var vodColsState by remember { mutableIntStateOf(7) }
    val sectionIndex = when (m.section) { "tv" -> if (m.guideFull) 2 else 1; "movies" -> 3; "shows" -> 4; else -> 5 }

    val fr = remember { FocusRequester() }
    LaunchedEffect(m.resumeAsk == null) { if (m.resumeAsk == null) try { fr.requestFocus() } catch (_: Exception) {} }     // the question over: the list has the keys again
    LaunchedEffect(m.section) { if (vod) { m.openVod(vodKindNow); if (m.vodCats.getOrNull(m.vodCat)?.id.let { it == "*cont" || it == "*fav" || it == "*rec" }) m.selectVodCat(m.vodCat, now = true) } }
    LaunchedEffect(Unit) {
        fr.requestFocus()
        // coming back from full screen the list stays on the channel you left; at start-up it begins at the top
        val i = shown.indexOfFirst { it.key == m.lastKey }
        if (i >= 0 && !m.listFresh) m.row = i
    }
    // Off the guide the selection is simply "now".
    // (also when the guide data arrives or another channel is selected: the window follows the selected channel's programme on now)
    LaunchedEffect(m.level, m.now, m.row, m.epg, shown.size) {
        if (m.level != 0) { m.cursor = m.now; winStart = nowStart() }
    }
    LaunchedEffect(shown.size) { if (m.row >= shown.size) m.row = (shown.size - 1).coerceAtLeast(0) }

    val epg = m.epg
    val rowCh = shown.getOrNull(m.row)
    val curBlocks = remember(epg, rowCh, base) { if (rowCh == null) emptyList() else blocksFor(epg, rowCh, base - 6 * 3_600_000L, base + 40 * 3_600_000L) }
    val bi = blockAt(curBlocks, m.cursor)
    // handed to the rows as holders, so a press that only moves the selection does not make every visible row start over
    val curBlocksS = androidx.compose.runtime.rememberUpdatedState(curBlocks)
    val biS = androidx.compose.runtime.rememberUpdatedState(bi)
    val selBlock = curBlocks.getOrNull(bi)

    fun moveCursor(t: Long) {
        m.cursor = t
        if (t >= winStart + SPAN || t < winStart) winStart = half(t)
    }
    fun leaveGuide() { day = 0; dayFocus = false; m.level = 1; m.guideFull = false; m.cursor = m.now; winStart = nowStart() }
    fun activateRail() {
        when (m.railIndex) {
            0 -> m.searchOpen = true
            1 -> { m.section = "tv"; m.guideFull = false; m.level = 1 }
            2 -> { m.section = "tv"; m.guideFull = true; if (shown.isNotEmpty()) { m.level = 0; m.cursor = m.now; winStart = nowStart() } }
            3 -> { m.section = "movies"; m.guideFull = false }
            4 -> { m.section = "shows"; m.guideFull = false }
            5 -> m.recOpen = true
            6 -> m.settingsOpen = true
        }
    }
    fun play(c: Channel, at: Long = 0L) { if (at > 0) m.playCatchup(c, shown, at) else m.playFrom(c, shown) }
    var okLong by remember { mutableStateOf(false) }
    var menuCh by remember { mutableStateOf<Channel?>(null) }
    var menuIdx by remember { mutableIntStateOf(0) }
    var okDown by remember { mutableStateOf(false) }

    val ctx0 = androidx.compose.ui.platform.LocalContext.current
    var lastBack by remember { mutableLongStateOf(0L) }
    val exitMode = m.ui("backexit", "once")
    androidx.activity.compose.BackHandler(enabled = m.level == 2 && exitMode != "once" && !m.playing.let { it != null }) {
        if (exitMode == "twice") {
            val t = android.os.SystemClock.uptimeMillis()
            if (t - lastBack < 2000) (ctx0 as? android.app.Activity)?.finish()
            else { lastBack = t; android.widget.Toast.makeText(ctx0, "Press Back again to exit", android.widget.Toast.LENGTH_SHORT).show() }
        }
    }
    // The side panels. The layout goes straight to where they end up, once; the slide is only drawing (a shift of each panel),
    // so nothing is measured or recomposed while it runs. Full is a longer, softer slide, Light a short one, Off none.
    val tRail = when (m.level) { 2 -> fs * 11.5f; 1 -> fs * 3.4f; else -> 0.dp }
    val tGroups = if (m.level == 0) 0.dp else fs * 14f
    val slideMs = if (Th.motionFull) 280 else if (Th.motionOn) 150 else 0
    val slide = remember { androidx.compose.animation.core.Animatable(1f) }
    // a screen that has just opened (coming back from the player, say) starts with its panels closed and slides them out
    var fromRail by remember { mutableStateOf(0.dp) }; var toRail by remember { mutableStateOf(0.dp) }
    var fromGroups by remember { mutableStateOf(0.dp) }; var toGroups by remember { mutableStateOf(0.dp) }
    var sliding by remember { mutableStateOf(false) }
    val firstSlide = remember { booleanArrayOf(true) }
    LaunchedEffect(tRail, tGroups) {
        if (firstSlide[0]) { firstSlide[0] = false; if (slideMs != 0) { withFrameNanos { }; withFrameNanos { } } }   // not during the screen's heavy first frames
        if (slideMs == 0) {
            fromRail = tRail; toRail = tRail; fromGroups = tGroups; toGroups = tGroups; slide.snapTo(1f); sliding = false
        } else {
            val p = slide.value
            fromRail = fromRail + (toRail - fromRail) * p; fromGroups = fromGroups + (toGroups - fromGroups) * p   // from wherever a slide that was cut short had got to
            toRail = tRail; toGroups = tGroups
            sliding = true; slide.snapTo(0f)
            slide.animateTo(1f, androidx.compose.animation.core.tween(slideMs, easing = androidx.compose.animation.core.FastOutSlowInEasing))
            fromRail = tRail; fromGroups = tGroups; sliding = false
        }
    }
    // the widths the panels are laid out at: the larger of where they were and where they are going, so a closing panel is still there to slide away
    val moving = sliding || tRail != toRail || tGroups != toGroups
    val railW = if (moving) maxOf(maxOf(fromRail, toRail), tRail) else tRail
    val groupsW = if (moving) maxOf(maxOf(fromGroups, toGroups), tGroups) else tGroups
    val contentX = minOf(tRail, fs * 3.4f) + tGroups
    val slideDens = androidx.compose.ui.platform.LocalDensity.current
    // where each panel is drawn right now (read only while drawing)
    fun curRailPx(): Float = with(slideDens) { (fromRail + (toRail - fromRail) * slide.value).toPx() }
    fun curGroupsPx(): Float = with(slideDens) { (fromGroups + (toGroups - fromGroups) * slide.value).toPx() }
    fun curContentPx(): Float = minOf(curRailPx(), with(slideDens) { (fs * 3.4f).toPx() }) + curGroupsPx()
    BoxWithConstraints(
        Modifier.fillMaxSize().background(Th.bg).clipToBounds()
            .focusRequester(fr).focusable()
            .onPreviewKeyEvent { e ->
                val k = e.key
                val ok = k == Key.DirectionCenter || k == Key.Enter || k == Key.NumPadEnter
                if (e.type == KeyEventType.KeyDown) m.userMoved = true
                if (e.type == KeyEventType.KeyUp) {
                    if (ok && m.level == 0 && vod && okDown) {
                        okDown = false
                        if (!okLong) m.vodItems.getOrNull(m.vodIdx)?.let { v -> if (v.kind == "movie") m.openMovie(v) else m.openEpisodes(v) }
                        okLong = false
                        return@onPreviewKeyEvent true
                    }
                    if (ok && m.level == 0 && tv && okDown) {
                        okDown = false
                        if (!okLong) rowCh?.let { c ->
                            val b = selBlock
                            val ended = b != null && !b.gap && b.stop <= m.now
                            if (ended && c.archiveDays > 0) play(c, b!!.start) else play(c)
                        }
                        okLong = false
                        return@onPreviewKeyEvent true
                    }
                    return@onPreviewKeyEvent false
                }
                if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
                menuCh?.let { mc ->
                    val n = m.favLists.size + 2
                    when {
                        k == Key.DirectionUp -> menuIdx = (menuIdx - 1 + n) % n
                        k == Key.DirectionDown -> menuIdx = (menuIdx + 1) % n
                        ok && e.nativeKeyEvent.repeatCount == 0 -> if (menuIdx == m.favLists.size + 1) { m.toggleRecord(mc); menuCh = null } else if (menuIdx < m.favLists.size) m.toggleInList(menuIdx, mc.key) else { val i = m.newList(); m.toggleInList(i, mc.key) }
                        k == Key.Back || k == Key.Escape || k == Key.Menu -> menuCh = null
                    }
                    return@onPreviewKeyEvent true
                }
                val rep = e.nativeKeyEvent.repeatCount
                val fast = if (rep >= 24) 3 else if (rep >= 10) 2 else 1      // holding a direction speeds up
                val up = k == Key.DirectionUp; val down = k == Key.DirectionDown
                val left = k == Key.DirectionLeft; val right = k == Key.DirectionRight
                val back = k == Key.Back || k == Key.Escape
                val home = k == Key.MoveHome; val end = k == Key.MoveEnd
                val pgUp = k == Key.PageUp || home; val pgDn = k == Key.PageDown || end
                if (rep == 0 && k == Key.L && m.section == "tv") { if (m.playLast()) return@onPreviewKeyEvent true }
                if (rep == 0 && (k == Key.E || k == Key.Guide) && m.section == "tv" && !dayFocus) {
                    if (m.guideFull) leaveGuide() else { m.guideFull = true; if (shown.isNotEmpty()) { m.level = 0; m.cursor = m.now; winStart = nowStart() } }
                    return@onPreviewKeyEvent true
                }
                when (m.level) {
                    2 -> when {
                        up -> { m.railIndex = if (m.railIndex <= 0) 6 else m.railIndex - 1; true }
                        down -> { m.railIndex = if (m.railIndex >= 6) 0 else m.railIndex + 1; true }
                        right -> { m.level = 1; true }
                        ok && rep == 0 -> { activateRail(); true }
                        // Back at the left-most menu with the live preview playing opens it full screen (otherwise it behaves as before)
                        back && rep == 0 && tv && !m.guideFull && Th.styleId != "guide" && m.previewActive && m.ui("preview", m.previewDefault) == "on" && (m.ui("backplay", "full") == "full" || exitMode == "off") &&
                            m.playing == null && !m.settingsOpen && m.previewCh != null -> { play(m.previewCh!!); true }
                        else -> left
                    }
                    1 -> when {
                        m.section == "rec" -> {
                            val menu = m.recMenu
                            val cur = m.recFiles.getOrNull(m.recIdx)
                            if (menu != null) when {
                                up -> { m.recMenuIdx = (m.recMenuIdx - 1).coerceAtLeast(0); true }
                                down -> { m.recMenuIdx = (m.recMenuIdx + 1).coerceAtMost(menu.size - 1); true }
                                ok && rep == 0 -> { if (cur != null) m.recAction(menu[m.recMenuIdx].first, cur); true }
                                back || left -> { m.recMenu = null; true }
                                else -> true
                            } else when {
                                up -> { m.recIdx = (m.recIdx - 1).coerceAtLeast(0); true }
                                down -> { m.recIdx = (m.recIdx + 1).coerceAtMost((m.recFiles.size - 1).coerceAtLeast(0)); true }
                                pgUp -> { m.recIdx = if (home) 0 else (m.recIdx - 8).coerceAtLeast(0); true }
                                pgDn -> { m.recIdx = if (end) (m.recFiles.size - 1).coerceAtLeast(0) else (m.recIdx + 8).coerceAtMost((m.recFiles.size - 1).coerceAtLeast(0)); true }
                                ok && rep == 0 -> { cur?.let { m.playRec(it) }; true }
                                right || k == Key.Menu || k == Key.Delete || k == Key.F -> { cur?.let { m.recMenu = m.recOptions(it); m.recMenuIdx = 0 }; true }
                                left || back -> { m.railIndex = sectionIndex; m.level = 2; true }
                                else -> false
                            }
                        }
                        vod -> when {
                            up || down || pgUp || pgDn -> {
                                val n = m.vodCats.size
                                if (n > 0) {
                                    val step = when { up -> -1; down -> 1; home -> -100000; end -> 100000; pgUp -> -8; else -> 8 }
                                    val ni = if (up || down) (m.vodCat + step + n) % n else (m.vodCat + step).coerceIn(0, n - 1)
                                    m.selectVodCat(ni)
                                }
                                true
                            }
                            k == Key.S || k == Key.MediaPlayPause -> { m.cycleVodSort(); true }
                            left || back -> { m.railIndex = sectionIndex; m.level = 2; true }
                            right || ok && rep == 0 -> { if (m.vodItems.isNotEmpty()) { m.level = 0; m.vodIdx = 0 }; true }
                            else -> false
                        }
                        !tv -> { if (left || back) { m.railIndex = sectionIndex; m.level = 2 }; true }
                        k == Key.F || k == Key.Menu -> { entries.getOrNull(gIdx)?.takeIf { it.startsWith(AppModel.G_CODE) }?.let { m.togglePin(it.removePrefix(AppModel.G_CODE)) }; true }
                        up || down || pgUp || pgDn -> {
                            val step = when { up -> -1; down -> 1; home -> -100000; end -> 100000; pgUp -> -8; else -> 8 }
                            val n = entries.size
                            val ni = if (up || down) (gIdx + step + n) % n else (gIdx + step).coerceIn(0, n - 1)
                            m.selectGroup(entries[ni]); m.row = 0; true
                        }
                        left || back -> { m.railIndex = sectionIndex; m.level = 2; true }
                        ok && rep == 0 && (entries.getOrNull(gIdx) ?: "").startsWith(AppModel.G_CODE) -> { m.toggleCode(entries[gIdx]!!.removePrefix(AppModel.G_CODE)); true }
                        right || ok && rep == 0 -> {
                            if (shown.isNotEmpty()) { m.level = 0; m.row = 0; m.cursor = m.now; winStart = nowStart() }
                            true
                        }
                        else -> false
                    }
                    else -> if (vod) {
                        val n = m.vodItems.size
                        val c = vodColsState
                        when {
                            m.ctxOpen -> {              // the menu on a title
                                when {
                                    up && rep == 0 -> m.ctxIdx = (m.ctxIdx + 1) % 2
                                    down && rep == 0 -> m.ctxIdx = (m.ctxIdx + 1) % 2
                                    ok && rep == 0 -> {
                                        val it = m.vodItems.getOrNull(m.vodIdx)
                                        m.ctxOpen = false
                                        if (it != null) { if (m.ctxIdx == 0) m.toggleVodFav(it) else { m.detailsOpen = true; m.detailsDy = 0 } }
                                    }
                                    (back || left || k == Key.Menu) && rep == 0 -> m.ctxOpen = false
                                }
                                true
                            }
                            m.detailsOpen -> {          // the whole description: Up/Down scroll, anything else closes it
                                when {
                                    up -> m.detailsDy = (m.detailsDy - 160).coerceAtLeast(0)
                                    down -> m.detailsDy += 160
                                    rep == 0 -> { m.detailsOpen = false; m.detailsDy = 0 }
                                }
                                true
                            }
                            (k == Key.I || k == Key.Info) && rep == 0 && n > 0 -> { m.detailsOpen = true; m.detailsDy = 0; true }   // the whole description, from anywhere in the list
                            m.sortFocus -> {
                                when {
                                    left -> m.setVodSortIndex((m.vodSortIndex - 1).coerceAtLeast(0))
                                    right -> m.setVodSortIndex((m.vodSortIndex + 1).coerceAtMost(m.vodSortLabels.size - 1))
                                    down || ok || back -> m.sortFocus = false
                                }
                                true
                            }
                            up -> { if (m.vodIdx - c * fast >= 0) m.vodIdx -= c * fast else if (m.vodIdx - c >= 0) m.vodIdx %= c else if (m.vodSortable && rep == 0) m.sortFocus = true; true }
                            down -> { if (m.vodIdx + c * fast < n) m.vodIdx += c * fast else if (m.vodIdx + c < n) m.vodIdx += c else if (m.vodIdx / c < (n - 1) / c) m.vodIdx = n - 1; true }
                            left -> { if (m.vodIdx % c == 0) m.level = 1 else m.vodIdx--; true }
                            right -> { if (c > 1 && m.vodIdx < n - 1 && m.vodIdx % c < c - 1) m.vodIdx++; true }   // along the row only; Down moves to the next row
                            pgUp -> { m.vodIdx = if (home) 0 else (m.vodIdx - c * 2).coerceAtLeast(0); true }
                            pgDn -> { m.vodIdx = if (end) (n - 1).coerceAtLeast(0) else (m.vodIdx + c * 2).coerceAtMost((n - 1).coerceAtLeast(0)); true }
                            k == Key.Menu && rep == 0 && n > 0 -> { m.ctxOpen = true; m.ctxIdx = 0; true }   // like a right click
                            k == Key.F -> { m.vodItems.getOrNull(m.vodIdx)?.let { m.toggleVodFav(it) }; true }
                            k == Key.S || k == Key.MediaPlayPause -> { m.cycleVodSort(); true }
                            ok -> {
                                if (rep == 0) { okDown = true; okLong = false }
                                if (rep == 1) { m.vodItems.getOrNull(m.vodIdx)?.let { m.toggleVodFav(it) }; okLong = true }
                                true
                            }
                            back -> { m.level = 1; true }
                            else -> false
                        }
                    } else if (dayFocus) when {
                        left -> { setDay(day - 1); true }
                        right -> { setDay(day + 1); true }
                        k == Key.Home || k == Key.MoveHome -> { setDay(0); true }
                        down || ok || back -> { dayFocus = false; true }
                        else -> true
                    } else when {
                        k == Key.LeftBracket && !listMode -> { setDay(day - 1); true }
                        k == Key.RightBracket && !listMode -> { setDay(day + 1); true }
                        up -> { if (m.row > 0) m.row = (m.row - fast).coerceAtLeast(0) else if (!listMode && rep == 0) dayFocus = true; true }
                        down -> { if (m.row < shown.size - 1) m.row = (m.row + fast).coerceAtMost(shown.size - 1); true }
                        pgUp -> { m.row = if (home) 0 else (m.row - 8).coerceAtLeast(0); true }
                        pgDn -> { m.row = if (end) (shown.size - 1).coerceAtLeast(0) else (m.row + 8).coerceAtMost((shown.size - 1).coerceAtLeast(0)); true }
                        left -> {
                            val p = curBlocks.getOrNull(bi - 1)
                            if (Th.styleId == "list") leaveGuide() else if (p != null) moveCursor(p.start) else if (day > minDay()) setDay(day - 1, "end") else leaveGuide()
                            true
                        }
                        right -> { if (Th.styleId != "list") { val nx = curBlocks.getOrNull(bi + 1); if (nx != null) moveCursor(nx.start) else if (day < 6) setDay(day + 1, "start") }; true }
                        k == Key.Menu -> { menuCh = rowCh; menuIdx = 0; true }
                        k == Key.F -> { rowCh?.let { m.toggleFav(it) }; true }
                        ok -> {
                            if (rep == 0) { okDown = true; okLong = false }
                            if (rep == 1) { rowCh?.let { m.toggleFav(it) }; okLong = true }
                            true
                        }
                        k == Key.MediaRewind || k == Key.MediaPrevious || k == Key.R -> {
                            val b = selBlock; val c = rowCh
                            if (b != null && c != null && !b.gap && c.archiveDays > 0 && b.start < m.now) play(c, b.start)
                            true
                        }
                        back -> { leaveGuide(); true }
                        else -> false
                    }
                }
            }
    ) {
        val W = maxWidth
        val H = maxHeight
        val axisW = W - fs * 3f
        val chanW = axisW * (if (listMode) 0.3f else 0.27f)
        val progW = axisW - chanW
        val pxs = progW / SPAN.toFloat()           // dp per millisecond

        // ---- content (slides right while the menus are open)
        // Movies and shows in list view fit in what the menus leave, so the details pane is not pushed off the screen while they are open
        val vodList = vod && m.ui("vodview", "posters") == "list"
        Box(Modifier.offset(x = contentX).graphicsLayer { translationX = curContentPx() - with(slideDens) { contentX.toPx() } }.requiredSize(if (vodList) (W - contentX).coerceAtLeast(fs * 20f) else W, H)) {
            if (vod) {
                SideEffect { vodColsState = vodColumns(W, fs, vodList) }
                VodContent(m, if (vodList) (W - contentX).coerceAtLeast(fs * 20f) else W, H, m.level)
                return@Box
            }
            
            if (!tv) { ComingSoon(m.section); return@Box }
            val pvW = W * Th.previewFrac
            val pvH = pvW * 9f / 16f
            if (!m.guideFull && Th.styleId != "guide") {
                val pvX = if (Th.side == "right") W - contentX - fs * 1.5f - pvW else fs * 1.5f
                DisposableEffect(Unit) { onDispose { m.tileRect = null } }
                Box(Modifier.offset(pvX, fs).size(pvW, pvH).onGloballyPositioned { m.tileRect = it.boundsInRoot() }.clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(Color.Black)) {
                    LaunchedEffect(m.holdLogo) { if (m.holdLogo) { kotlinx.coroutines.delay(1500); m.holdLogo = false; m.tileSnap = null } }      // never hide it for good
                    if (!m.holdLogo && m.playing == null) Logo(rowCh?.logo, modifier = Modifier.align(Alignment.Center).size(pvW * 0.3f, pvH * 0.3f))
                    if (m.previewActive && m.ui("preview", m.previewDefault) == "on" && !vod && (m.playing == null || !m.inFull) && (!m.exiting || m.docking) && !m.settingsOpen) m.previewCh?.let { LivePreview(m, it) }
                    // the last full-screen frame, over the preview until its first picture is on screen (600 ms at most) while the preview's surface gets its first picture,
                    // so the hand-over shows no black frame; the live picture is under it and carries straight on
                    m.tileSnap?.let { Image(it, null, contentScale = ContentScale.Fit, modifier = Modifier.fillMaxSize()) }
                    LaunchedEffect(m.tileSnap) { if (m.tileSnap != null) { kotlinx.coroutines.delay(600); m.tileSnap = null; m.holdLogo = false } }      // the cap; normally the frame signal in LivePreview clears it sooner
                }
                val ix = if (Th.side == "right") fs * 1.5f else fs * 1.5f + pvW + fs * 1.5f
                val iw = (W - fs * 3.5f - pvW - fs * 1.5f - contentX).coerceAtLeast(0.dp)
                Column(Modifier.offset(ix, fs).width(iw), verticalArrangement = Arrangement.spacedBy(fs * 0.4f)) {
                    val b = selBlock
                    val live = b != null && !b.gap && b.start <= m.now && m.now < b.stop
                    Text(if (b != null) (if (b.gap) "No information" else b.title) else rowCh?.name.orEmpty(),
                        color = Th.text, fontSize = fsp(2f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    if (b != null && !b.gap) Row(horizontalArrangement = Arrangement.spacedBy(fs), verticalAlignment = Alignment.CenterVertically) {
                        Text("${clock(b.start)} – ${clock(b.stop)}", color = Th.text2, fontSize = fsp(1.2f))
                        if (live) {
                            val f = ((m.now - b.start).toFloat() / (b.stop - b.start).coerceAtLeast(1)).coerceIn(0f, 1f)
                            Box(Modifier.width(fs * 7f).height(5.dp).clip(RoundedCornerShape(2.dp)).background(Th.line)) {
                                Box(Modifier.fillMaxWidth(f).fillMaxHeight().background(Th.text))
                            }
                            Text("${((b.stop - m.now) / 60_000L).coerceAtLeast(0)} min", color = Th.text2, fontSize = fsp(1.2f))
                        }
                    }
                    if (b != null && b.desc.isNotBlank()) Text(b.desc, color = Th.muted, fontSize = fsp(1f), maxLines = 4, overflow = TextOverflow.Ellipsis)
                }
            }

            // time axis
            val axisY = if (m.guideFull || Th.styleId == "guide") fs * 1.2f else fs + pvH + fs * 1.2f
            val axisH = if (listMode) 0.dp else fs * 1.8f
            if (!listMode) Box(Modifier.offset(fs * 1.5f, axisY).size(axisW, axisH)) {
                Box(Modifier.width(chanW - fs * 0.6f).height(axisH - fs * 0.2f), contentAlignment = Alignment.Center) {
                    Text(if (dayFocus) "◂  ${dayName(day)}  ▸" else if (day == 0) dayFmt.format(Date(m.now)) + clock(m.now) else dayName(day) + java.text.SimpleDateFormat(", d MMM", java.util.Locale.getDefault()).format(Date(dayStartMs(day))),
                        color = if (dayFocus) Th.text else Th.accent, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold,
                        maxLines = 1, overflow = TextOverflow.Ellipsis, textAlign = TextAlign.Center)
                }
                for (i in 0 until (SPAN / HALF).toInt().coerceAtLeast(1)) Text(clock(winStart + i * HALF), color = Th.text2, fontSize = fsp(1.05f),
                    modifier = Modifier.offset(chanW + pxs * (i * HALF).toFloat()))
                Box(Modifier.align(Alignment.BottomStart).fillMaxWidth().height(1.dp).background(Th.line))
            }

            // rows
            val listY = axisY + axisH + 2.dp
            val listH = H - listY - fs * 0.4f
            val ls = rememberLazyListState()
            // Android views (a RecyclerView) or Compose rows; see Settings > Layout > Channel list, and RowList.kt
            val views = when (m.ui("rowlist", "auto")) { "views" -> true; "compose" -> false; else -> Th.lowEnd }
            val ctl = remember { RowListCtl() }
            // programme titles on every row, or only on the chosen one (the lighter way, which small boxes start with)
            val allTitles = when (m.ui("rowtitles", "auto")) { "all" -> true; "selected" -> false; else -> views || !Th.lowEnd }
            LaunchedEffect(m.listFresh, shown.size) {
                if (m.listFresh && shown.isNotEmpty()) {
                    m.row = 0
                    if (views) ctl.scrollTo(0) else ls.scrollToItem(0)
                    withFrameNanos { }
                    if (views) ctl.scrollTo(0) else ls.scrollToItem(0)
                    m.listFresh = false
                }
            }
            // until something is played or a key is pressed, whatever the list ends up holding starts at its top
            LaunchedEffect(shown.size, shown.firstOrNull()?.id) {
                if (!m.everPlayed && !m.userMoved && shown.isNotEmpty()) { m.row = 0; if (views) ctl.scrollTo(0) else ls.scrollToItem(0) }
            }
            val rowH = if (listMode) fs * 4.8f else fs * 3.3f
            LaunchedEffect(m.row, shown.size) {
                if (views) { ctl.ensureVisible(m.row); return@LaunchedEffect }
                val vis = ls.layoutInfo.visibleItemsInfo
                if (vis.isEmpty()) { ls.scrollToItem(m.row); return@LaunchedEffect }
                val first = vis.first().index
                val last = vis.last().let { if (it.offset + it.size > ls.layoutInfo.viewportEndOffset) it.index - 1 else it.index }
                if (m.row < first) ls.scrollToItem(m.row)
                else if (m.row > last) ls.scrollToItem((m.row - (last - first)).coerceAtLeast(0))
            }
            if (shown.isEmpty()) {
                val hint = when (m.group) {
                    AppModel.G_FAV -> "No favourites yet. Hold OK on a channel (or press Menu) to add one."
                    AppModel.G_RECENT -> "Nothing watched yet"
                    else -> "No channels here"
                }
                Text(hint, color = Th.muted, fontSize = fsp(1.2f), modifier = Modifier.offset(fs * 1.5f + chanW + fs, listY + fs * 2f))
            }
            if (views) {
                val dens = androidx.compose.ui.platform.LocalDensity.current
                val favsNow = m.favs
                val recNow = m.recording.keys.toHashSet()
                val activeNow = m.level == 0
                // a small box, while the groups are being browsed: rows are worked out for the visible window only, without the selection (the full guide, with its padding and selection, once the channel list has the focus)
                val lite = !listMode && m.level != 0 && when (m.ui("guidelite", "auto")) { "on" -> true; "off" -> false; else -> Th.lowEnd }
                val spec = with(dens) {
                    RowSpec(fs.toPx(), dens.density, chanW.toPx(), rowH.toPx(), axisW.toPx(), pxs.toPx(), listMode, winStart, if (listMode || lite) m.now else 0L,
                        allTitles, (fs * Th.cr * 0.25f).toPx(), Th.motionFull, SPAN, lite,
                        Th.text.toArgb(), Th.muted.toArgb(), Th.accent.toArgb(), Th.bg.toArgb(), Th.cell.toArgb(), Th.cellLo.toArgb(), Th.cellHi.toArgb(),
                        Th.line.toArgb(), Th.star.toArgb(), Th.fontId)
                }
                val viewH = with(dens) { listH.toPx() }
                androidx.compose.ui.viewinterop.AndroidView(
                    factory = { ctl.create(it) },
                    modifier = Modifier.offset(fs * 1.5f, listY).size(axisW, listH),
                    update = { ctl.update(shown, spec, epg, favsNow, recNow, m.row, activeNow, curBlocks, bi, viewH) })
            } else
            LazyColumn(Modifier.offset(fs * 1.5f, listY).size(axisW, listH), state = ls) {
                itemsIndexed(shown, key = { _, c -> c.id }) { i, c ->
                    // only the row that gains or loses the selection redraws, not every row on screen
                    val cur by remember(i) { androidx.compose.runtime.derivedStateOf { i == m.row } }
                    // rows other than the selected one only need what is on screen
                    val blocks = if (cur) curBlocksS.value else remember(epg, c.id, winStart) { blocksFor(epg, c, winStart - 3_600_000L, winStart + SPAN + 3_600_000L) }
                    GuideRow(m, c, i, cur, blocks, winStart, chanW, pxs, rowH, if (cur) biS.value else -1, listMode, axisW)
                }
            }
            // the "now" line
            if (!listMode && m.now >= winStart && m.now < winStart + SPAN) {
                Box(Modifier.offset(fs * 1.5f + chanW + pxs * (m.now - winStart).toFloat(), axisY + axisH - fs * 0.3f)
                    .width(2.dp).height(listH + fs * 0.3f).background(Th.accent))
            }
        }

        // ---- the favourite star, top right of what is visible
        if (tv && !m.guideFull && rowCh != null && rowCh.key in m.favs)
            Text(sym("★"), color = Th.star, fontSize = fsp(1.6f), modifier = Modifier.align(Alignment.TopEnd).padding(top = fs, end = fs))

        // ---- groups
        Box(Modifier.offset(x = minOf(tRail, fs * 3.4f))
            .graphicsLayer {
                val rail34 = with(slideDens) { (fs * 3.4f).toPx() }
                translationX = (minOf(curRailPx(), rail34) - minOf(with(slideDens) { tRail.toPx() }, rail34)) - (with(slideDens) { groupsW.toPx() } - curGroupsPx())
            }
            .width(groupsW).fillMaxHeight().clipToBounds()) {
            if (tv || vod) {
                // worked out when the groups change, not on every press that moves the channel list
                val glabels = remember(vod, entries, m.vodCats, m.expandedCode, m.ui("groupby", "off"), m.ui("pins", "")) { if (vod) m.vodCats.map { it.name } else entries.map { label(it) } }
                val gcur = if (vod) m.vodCat else gIdx
                // its own function, so a press that only moves the channel list skips it (its inputs are the same objects)
                GroupList(m, glabels, entries, gcur, vod, H)
            }
        }

        // ---- rail (drawn last of the panels)
        Box(Modifier
            // a plain rectangle clip while the rail slides (a path-shaped clip costs the renderer a mask pass every frame)
            .drawWithContent {
                val w = minOf(curRailPx(), size.width)
                clipRect(0f, 0f, w, size.height) { this@drawWithContent.drawContent() }
            }
            .width(railW).fillMaxHeight().background(Th.bgAlt).clipToBounds()) {
            Column(Modifier.offset(fs * 0.5f, fs), verticalArrangement = Arrangement.spacedBy(fs * 0.4f)) {
                RailItem(m, "search", "Search", 0, tRail, sectionIndex)
                RailItem(m, "tv", "TV", 1, tRail, sectionIndex)
                RailItem(m, "guide", "Guide", 2, tRail, sectionIndex)
                RailItem(m, "movies", "Movies", 3, tRail, sectionIndex)
                RailItem(m, "shows", "Shows", 4, tRail, sectionIndex)
                RailItem(m, "rec", "Recordings", 5, tRail, sectionIndex)
            }
            Box(Modifier.align(Alignment.BottomStart).offset(fs * 0.5f, -fs * 1.5f)) { RailItem(m, "settings", "Settings", 6, tRail, sectionIndex) }
        }
        menuCh?.let { ChannelMenu(m, it, menuIdx) }
    }
}

@Composable
private fun RailItem(m: AppModel, glyph: String, label: String, index: Int, railW: Dp, sectionIndex: Int) {
    val fs = LocalFs.current
    val picked = if (m.level == 2) m.railIndex == index else index == sectionIndex && m.level >= 1
    val strong = m.level == 2
    Box(Modifier.width((railW - fs).coerceAtLeast(0.dp)).height(fs * 2.8f).clip(RoundedCornerShape(fs * Th.cr * 0.4f))
        .background(if (!picked) Color.Transparent else if (strong) Th.accent else Th.line)) {
        val col = if (picked && strong) Th.bg else Th.text2
        val ix = if (m.level == 2) fs * 0.9f else ((railW - fs) - fs * 1.5f) / 2
        Box(Modifier.offset(ix.coerceAtLeast(0.dp), 0.dp).align(Alignment.CenterStart)) { NavIcon(glyph, col, fs * 1.5f) }
        if (m.level == 2) Text(label, color = if (picked && strong) Th.bg else Th.text, fontSize = fsp(1.15f), maxLines = 1,
            modifier = Modifier.align(Alignment.CenterStart).padding(start = fs * 3f))
    }
}

@Composable
private fun GuideRow(m: AppModel, c: Channel, index: Int, cur: Boolean, blocks: List<Blk>, winStart: Long,
                     chanW: Dp, pxs: Dp, rowH: Dp, selIdx: Int, listMode: Boolean = false, axisW: Dp = 0.dp, tm: androidx.compose.ui.text.TextMeasurer? = null) {
    val fs = LocalFs.current
    val active = cur && m.level == 0
    Box(Modifier.fillMaxWidth().height(rowH)) {
        // the chosen row: in the guide just the channel's end of it (the programme has its own highlight)
        if (cur) {
            if (listMode) Box(Modifier.fillMaxSize().padding(bottom = 1.dp).background(Th.cellLo))
            else Box(Modifier.width(chanW - 2.dp).fillMaxHeight().padding(vertical = 2.dp).clip(RoundedCornerShape(fs * Th.cr * 0.25f)).background(Th.cellLo))   // as tall as a programme cell
        }
        val fav = c.key in m.favs
        val rec = c.id in m.recording
        if (!cur && '◉' !in c.name) ChannelCellStatic(c, index, chanW, fav, rec, tm, Modifier.width(chanW).fillMaxHeight())
        else
        Row(Modifier.width(chanW).fillMaxHeight(), verticalAlignment = Alignment.CenterVertically) {
            Text(if (c.num > 0) "${c.num}" else "${index + 1}", color = if (cur) Th.accent else Th.muted, fontSize = fsp(0.95f),
                textAlign = TextAlign.End, maxLines = 1, modifier = Modifier.padding(start = fs * 0.2f).width(fs * 2.4f))
            Spacer(Modifier.width(fs * 0.6f))
            Box(Modifier.width(fs * 3.2f).fillMaxHeight(0.72f)) {
                if (c.logo != null) Logo(c.logo, Modifier.fillMaxSize())
            }
            Spacer(Modifier.width(fs * 0.5f))
            ChannelName(c.name, if (cur) Th.accent else Th.text, fsp(1f), Modifier.weight(1f), scroll = cur)
            if (c.id in m.recording) Text(sym("●"), color = Color(0xFFE53935), fontSize = fsp(0.9f), modifier = Modifier.padding(start = fs * 0.3f))
            if (c.key in m.favs) Text(sym("★"), color = Th.star, fontSize = fsp(1f), modifier = Modifier.padding(horizontal = fs * 0.4f))
            else Spacer(Modifier.width(fs * 1.2f))
        }
        if (listMode) {
            val ni = blockAt(blocks, m.now)
            val nowB = blocks.getOrNull(ni)?.takeIf { !it.gap }
            val nextB = blocks.getOrNull(ni + 1)?.takeIf { ni >= 0 && !it.gap }
            Column(Modifier.offset(chanW, 0.dp).width(axisW - chanW).fillMaxHeight().padding(horizontal = fs * 0.4f), verticalArrangement = Arrangement.spacedBy(fs * 0.2f, Alignment.CenterVertically)) {
                Text(nowB?.title ?: "No information", color = if (active) Th.accent else Th.text, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (nowB != null) {
                    val f = ((m.now - nowB.start).toFloat() / (nowB.stop - nowB.start).coerceAtLeast(1)).coerceIn(0f, 1f)
                    Box(Modifier.fillMaxWidth(0.55f).height(4.dp).clip(RoundedCornerShape(2.dp)).background(Th.line)) { Box(Modifier.fillMaxWidth(f).fillMaxHeight().background(Th.accent)) }
                }
                if (nextB != null) Text("Next   ${clock(nextB.start)}   ${nextB.title}", color = Th.muted, fontSize = fsp(0.85f), maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        } else CellsCanvas(blocks, winStart, pxs, rowH, selIdx, active, cur || when (m.ui("rowtitles", "auto")) { "all" -> true; "selected" -> false; else -> !Th.lowEnd }, tm, Modifier.offset(chanW, 0.dp).fillMaxHeight().width(pxs * SPAN.toFloat()).clipToBounds())
    }
}

/** The number shown at the left of a row. */
private fun rowNumber(c: Channel, index: Int): String = if (c.num > 0) "${c.num}" else "${index + 1}"

// The text of a row, laid out the same way where it is drawn and where it is prepared ahead of time (so the second finds the first's work in the cache).
private fun measureNum(tm: androidx.compose.ui.text.TextMeasurer, s: String, color: Color, size: androidx.compose.ui.unit.TextUnit, fam: androidx.compose.ui.text.font.FontFamily) =
    tm.measure(s, androidx.compose.ui.text.TextStyle(color = color, fontSize = size, fontFamily = fam), maxLines = 1, softWrap = false)

private fun measureName(tm: androidx.compose.ui.text.TextMeasurer, c: Channel, chanWpx: Float, f: Float, rec: Boolean, color: Color,
                        size: androidx.compose.ui.unit.TextUnit, fam: androidx.compose.ui.text.font.FontFamily): androidx.compose.ui.text.TextLayoutResult? {
    val avail = (chanWpx - f * 6.9f - f * 1.2f - (if (rec) f * 1.2f else 0f)).toInt()
    if (avail <= 0) return null
    return tm.measure(c.name, androidx.compose.ui.text.TextStyle(color = color, fontSize = size, fontFamily = fam, fontWeight = FontWeight.Bold),
        overflow = TextOverflow.Ellipsis, softWrap = false, maxLines = 1, constraints = androidx.compose.ui.unit.Constraints(maxWidth = avail))
}

/** The channel end of a row that is not selected, drawn in one pass (number, logo, name, markers). The selected row keeps the full version, whose name scrolls. */
@Composable
private fun ChannelCellStatic(c: Channel, index: Int, chanW: Dp, fav: Boolean, rec: Boolean, shared: androidx.compose.ui.text.TextMeasurer?, modifier: Modifier) {
    val fs = LocalFs.current
    val ctx = androidx.compose.ui.platform.LocalContext.current
    val tm = shared ?: androidx.compose.ui.text.rememberTextMeasurer(cacheSize = 600)
    val fam = Th.fontFamily
    val cMuted = Th.muted; val cText = Th.text; val cStar = Th.star
    val sNum = fsp(0.95f); val sName = fsp(1f); val sDot = fsp(0.9f)
    val url = c.logo
    var bmp by remember(url) { mutableStateOf(url?.let { ctx.imageLoader.memoryCache?.get(coil.memory.MemoryCache.Key(it))?.bitmap?.asImageBitmap() }) }
    LaunchedEffect(url) {
        if (url == null || bmp != null) return@LaunchedEffect
        val req = coil.request.ImageRequest.Builder(ctx).data(url).size(coil.size.Size(200, 200)).precision(coil.size.Precision.INEXACT).allowRgb565(true)
            .memoryCacheKey(url).crossfade(false).build()
        val r = ctx.imageLoader.execute(req)
        if (r is coil.request.SuccessResult) bmp = r.drawable.toBitmap().asImageBitmap()
    }
    androidx.compose.foundation.Canvas(modifier) {
        val f = fs.toPx(); val h = size.height
        // number, right-aligned in its column
        val nl = measureNum(tm, rowNumber(c, index), cMuted, sNum, fam)
        drawText(nl, topLeft = androidx.compose.ui.geometry.Offset(f * 0.2f + f * 2.4f - nl.size.width, (h - nl.size.height) / 2f))
        // logo, fitted in its box
        val b = bmp
        if (b != null) {
            val bx = f * 3.2f; val bh = h * 0.72f
            val sc = minOf(bx / b.width, bh / b.height)
            val dw = (b.width * sc).toInt().coerceAtLeast(1); val dh = (b.height * sc).toInt().coerceAtLeast(1)
            val ox = f * 3.2f + (bx - dw) / 2f; val oy = (h - dh) / 2f
            drawImage(b, dstOffset = androidx.compose.ui.unit.IntOffset(ox.toInt(), oy.toInt()), dstSize = androidx.compose.ui.unit.IntSize(dw, dh))
        }
        // name, cut with "…" before the markers
        val nx = f * 6.9f
        val tl = measureName(tm, c, chanW.toPx(), f, rec, cText, sName, fam)
        if (tl != null) {
            drawText(tl, topLeft = androidx.compose.ui.geometry.Offset(nx, (h - tl.size.height) / 2f))
            var mx = nx + tl.size.width + f * 0.3f
            if (rec) {
                val rl = tm.measure("\u25CF", androidx.compose.ui.text.TextStyle(color = Color(0xFFE53935), fontSize = sDot, fontFamily = Th.symbols), maxLines = 1)
                drawText(rl, topLeft = androidx.compose.ui.geometry.Offset(mx, (h - rl.size.height) / 2f)); mx += rl.size.width + f * 0.3f
            }
            if (fav) {
                val sl = tm.measure("\u2605", androidx.compose.ui.text.TextStyle(color = cStar, fontSize = sName, fontFamily = Th.symbols), maxLines = 1)
                drawText(sl, topLeft = androidx.compose.ui.geometry.Offset(mx + f * 0.1f, (h - sl.size.height) / 2f))
            }
        }
    }
}

/** One row's programme cells drawn in a single pass: a box and a label per programme, ten rows deep, was too much to build on a small stick. */
@Composable
private fun CellsCanvas(blocks: List<Blk>, winStart: Long, pxs: Dp, rowH: Dp, selIdx: Int, active: Boolean, titles: Boolean, shared: androidx.compose.ui.text.TextMeasurer?, modifier: Modifier) {
    val fs = LocalFs.current
    val tm = shared ?: androidx.compose.ui.text.rememberTextMeasurer(cacheSize = 600)
    val cCell = Th.cell; val cHi = Th.cellHi; val cAcc = Th.accent; val cBg = Th.bg; val cTxt = Th.text
    val size = fsp(0.9f)
    val corner = fs * Th.cr * 0.25f
    androidx.compose.foundation.Canvas(modifier) {
        val perMs = pxs.toPx(); val rh = rowH.toPx(); val fpx = fs.toPx()
        val top = 2.dp.toPx(); val h = rh - 4.dp.toPx(); val r = corner.toPx()
        blocks.forEachIndexed { bi, b ->
            val t0 = maxOf(b.start, winStart)
            val t1 = minOf(b.stop, winStart + SPAN)
            if (t1 > t0) {
                val sel = active && bi == selIdx
                val x = perMs * (t0 - winStart).toFloat()
                val full = perMs * (t1 - t0).toFloat()
                val w = (full - 3.dp.toPx()).coerceAtLeast(0f)
                drawRoundRect(if (sel) cAcc else if (b.gap) cCell else cHi, androidx.compose.ui.geometry.Offset(x, top),
                    androidx.compose.ui.geometry.Size(w, h), androidx.compose.ui.geometry.CornerRadius(r, r))
                if (titles && full > fpx * 2.5f) {
                    val pad = fpx * 0.7f
                    val avail = (w - pad - fpx * 0.3f).toInt()
                    if (avail > 0) {
                        val tl = tm.measure(b.title, androidx.compose.ui.text.TextStyle(color = if (sel) cBg else cTxt, fontSize = size),
                            overflow = TextOverflow.Ellipsis, softWrap = false, maxLines = 1,
                            constraints = androidx.compose.ui.unit.Constraints(maxWidth = avail))
                        drawText(tl, topLeft = androidx.compose.ui.geometry.Offset(x + pad, top + (h - tl.size.height) / 2f))
                    }
                }
            }
        }
    }
}


/** A live picture of the selected channel in the tile, with its sound (as on the desktop app). Coming back from full screen the channel that was playing simply
 *  carries on (the same player, no new connection). Otherwise it starts once the selection has rested, retries if the
 *  provider refuses, and is released when it leaves. */
@Composable
private fun LivePreview(m: AppModel, ch: Channel?) {
    val ctx = androidx.compose.ui.platform.LocalContext.current
    var player by remember { mutableStateOf<androidx.media3.exoplayer.ExoPlayer?>(null) }
    val holder = remember { arrayOfNulls<androidx.media3.exoplayer.ExoPlayer>(1) }
    var ownedId by remember { mutableStateOf<String?>(null) }
    var attempt by remember { mutableIntStateOf(0) }
    var restartKey by remember { mutableIntStateOf(0) }      // a preview that ended or stopped moving is opened again
    // hidden until the first frame, so the logo shows instead of a black box while it connects
    var shown by remember { mutableStateOf(false) }
    fun drop() { val o = holder[0]; if (o != null && m.livePreview?.second === o) { m.livePreview = null; m.previewPlayers.remove(o); o.release() } }
    fun set(p: androidx.media3.exoplayer.ExoPlayer?, id: String? = null) { drop(); m.previewCatchup = false; holder[0] = p; player = p; if (p != null) m.previewPlayers += p; if (p != null && id != null) m.livePreview = id to p }
    fun build(): androidx.media3.exoplayer.ExoPlayer {
        val tap = RecTap()      // a recording of this channel can copy what the player downloads, if the full-screen player carries it on
        val load = SwitchingLoadControl(Th.lowEnd, m.uiInt("buffer", 15) * 1000, full = false)
        return androidx.media3.exoplayer.ExoPlayer.Builder(ctx, armchairRenderers(ctx, m)).apply {
            setMediaSourceFactory(androidx.media3.exoplayer.source.DefaultMediaSourceFactory(teeFactory(androidx.media3.datasource.DefaultDataSource.Factory(ctx), tap), armchairExtractors()))
            setLoadControl(load)
        }.build().apply { volume = 1f; setAudioAttributes(PLAYER_AUDIO, true); trackSelectionParameters = trackSelectionParameters.buildUpon().setMaxVideoSizeSd().build() }      // a small picture needs no more
            .also { m.taps[it] = tap; m.loads[it] = load; armRing(ctx, m, it, tap) }
    }
    LaunchedEffect(ch?.id, attempt, restartKey) {
        if (player != null && ch?.id == ownedId && attempt == 0) return@LaunchedEffect   // the handed-over player
        // the preview that was left playing as Settings opened: this guide takes it back without a pause (or stops it if it is another channel)
        val kept = m.livePreview
        if (attempt == 0 && holder[0] == null && m.previewKept && kept != null) {
            m.previewKept = false
            if (ch != null && kept.first == ch.id && kept.second.playbackState != androidx.media3.common.Player.STATE_IDLE && kept.second.playerError == null && m.previewPlayers.contains(kept.second)) {
                set(kept.second, ch.id); return@LaunchedEffect
            }
            m.dropKeptPreview()
        }
        // (checked here, not while composing: the full-screen player hands itself over as it leaves)
        val h = m.handoff
        if (attempt == 0 && h != null && ch != null && h.first == ch.id) { m.handoff = null; set(h.second, ch.id); m.previewCatchup = m.handoffCatchup; m.previewOrigin = m.handoffOrigin; ownedId = ch.id; return@LaunchedEffect }
        // A small box keeps its one player and gives it the next channel: releasing a player waits for the video decoder to close, which
        // stalls the screen for every channel passed. It is only stopped here; it is released when the preview goes away.
        val old = holder[0]
        val reuse = Th.lowEnd && attempt == 0 && old != null && m.livePreview?.second === old && old.playerError == null
        if (reuse) {
            old!!.stop(); old.clearMediaItems(); shown = false; m.previewCatchup = false; ownedId = null
            m.livePreview = "" to old      // still ours, but not any channel's, so the full-screen player does not take it
        } else set(null)
        if (attempt == 0) kotlinx.coroutines.delay(if (Th.lowEnd) 900L else 500L)   // a small box waits until the selection has stopped moving
        if (m.away) return@LaunchedEffect
        if (ch != null && !ch.vod && !ch.url.startsWith("stalker:") && splitAuth(ch.url).second == null) {
            val item = androidx.media3.common.MediaItem.fromUri(ch.url)
            if (reuse && holder[0] === old && old != null) {
                old.setMediaItem(item); old.prepare(); old.playWhenReady = true
                m.livePreview = ch.id to old
            } else set(build().apply { setMediaItem(item); prepare(); playWhenReady = true }, ch.id)
        }
    }
    val backs = remember { m.backs }
    LaunchedEffect(m.backs) {
        val q = holder[0]
        if (m.backs != backs && (q == null || q.playbackState == androidx.media3.common.Player.STATE_IDLE)) { attempt = 0; ownedId = null; restartKey++ }
    }
    LaunchedEffect(m.playing != null) { val q = player; if (m.playing != null && !m.exiting && q != null && m.livePreview?.second === q) q.volume = 0f }
    DisposableEffect(Unit) { onDispose {
        // Settings opening: the preview keeps playing, and the guide picks it up again when it returns
        val mine = holder[0]
        if (m.settingsOpen && mine != null && m.livePreview?.second === mine) { m.previewKept = true; holder[0] = null; return@onDispose }
        drop(); holder[0] = null; m.handoff?.let { it.second.release(); m.handoff = null }
        // any preview player still held here (one the usual release missed) is stopped now: it would play on with nothing to show it
        val left = m.previewPlayers.toList(); m.previewPlayers.clear()
        for (q in left) { try { if (m.livePreview?.second === q) m.livePreview = null; q.release() } catch (_: Throwable) {} }
    } }
    val p = player ?: return
    val lostSound = remember(p) { booleanArrayOf(false) }      // another app plays now
    LaunchedEffect(p) {
        var lastPos = Long.MIN_VALUE; var still = 0
        while (true) {
            kotlinx.coroutines.delay(500)
            if ((m.away && !m.recordedFrom(p)) || lostSound[0] || p.playbackSuppressionReason != androidx.media3.common.Player.PLAYBACK_SUPPRESSION_REASON_NONE) { still = 0; continue }
            // an error means the provider said no; try again a few times, a little later each time
            if (p.playerError != null && attempt < 4) { kotlinx.coroutines.delay(700L * (attempt + 1)); attempt++; break }
            // A preview left running can end (the provider closes the stream), or stop moving: after a while it is opened again as a new one,
            // including after the errors above ran out.
            val st = p.playbackState; val pos = p.currentPosition
            if (st == androidx.media3.common.Player.STATE_ENDED) still += 6
            else if ((st != androidx.media3.common.Player.STATE_IDLE || p.playerError != null) && pos == lastPos) still++ else if (p.playerError == null) still = 0
            lastPos = pos
            if (st != androidx.media3.common.Player.STATE_IDLE && st != androidx.media3.common.Player.STATE_ENDED && !p.playWhenReady) p.playWhenReady = true
            if (still >= 24) {
                still = 0; attempt = 0; ownedId = null; restartKey++; break
            }
        }
    }
    DisposableEffect(p) {
        shown = p.playbackState == androidx.media3.common.Player.STATE_READY
        val l = object : androidx.media3.common.Player.Listener {
            override fun onRenderedFirstFrame() { shown = true }
            override fun onPlayWhenReadyChanged(playWhenReady: Boolean, reason: Int) { lostSound[0] = !playWhenReady && reason == androidx.media3.common.Player.PLAY_WHEN_READY_CHANGE_REASON_AUDIO_FOCUS_LOSS }
            override fun onPlaybackStateChanged(state: Int) { if (state == androidx.media3.common.Player.STATE_READY) shown = true }      // playing, so shown (the first-frame signal can be missed)
        }
        // A frame about to be drawn on this surface means the picture is really flowing: the still over it can go a moment later.
        val armed = java.util.concurrent.atomic.AtomicBoolean(true)
        val mainH = android.os.Handler(android.os.Looper.getMainLooper())
        val vl = androidx.media3.exoplayer.video.VideoFrameMetadataListener { _, _, _, _ ->
            if (m.docking && armed.compareAndSet(true, false)) mainH.postDelayed({ m.finishExit() }, 70)      // live pictures on the tile: the full-screen one can go
        }
        try { p.setVideoFrameMetadataListener(vl) } catch (_: Throwable) {}
        p.addListener(l); onDispose { p.removeListener(l); try { p.clearVideoFrameMetadataListener(vl) } catch (_: Throwable) {}; mainH.removeCallbacksAndMessages(null) }
    }
    androidx.compose.ui.viewinterop.AndroidView(
        // A small box shows the picture on a surface view, which the video hardware composes by itself; the texture view needs the
        // app's own graphics to redraw it for every video frame, which a Fire Stick HD cannot keep up with (see the profile in the chat).
        factory = { c -> (android.view.LayoutInflater.from(c).inflate(if (Th.lowEnd) R.layout.preview_view_surface else R.layout.preview_view, null) as androidx.media3.ui.PlayerView).also { it.setShutterBackgroundColor(android.graphics.Color.TRANSPARENT); it.player = p } },
        update = { it.player = p; it.alpha = if (shown) 1f else 0f; it.visibility = if (shown) android.view.View.VISIBLE else android.view.View.INVISIBLE },
        // a hair bigger than the tile on every side (the tile clips it): a surface the system places a pixel off leaves no thin line at an edge
        modifier = Modifier.layout { measurable, c ->
            val o = 2
            val pl = measurable.measure(androidx.compose.ui.unit.Constraints.fixed(c.maxWidth + 2 * o, c.maxHeight + 2 * o))
            layout(c.maxWidth, c.maxHeight) { pl.place(-o, -o) }
        })
}

/** A channel logo decoded small (like the desktop app's sourceSize), so a provider's huge PNGs don't stall scrolling. */
@Composable
fun Logo(url: String?, modifier: Modifier = Modifier) {
    val ctx = androidx.compose.ui.platform.LocalContext.current
    // A plain picture instead of Coil's AsyncImage: that sets up a lot for every row that scrolls into view, which a small box cannot afford.
    // A picture seen before is taken from the memory cache at once; a new one is fetched in the background.
    val cached = remember(url) { url?.let { ctx.imageLoader.memoryCache?.get(coil.memory.MemoryCache.Key(it))?.bitmap?.asImageBitmap() } }
    val bmp by produceState<androidx.compose.ui.graphics.ImageBitmap?>(cached, url) {
        if (url == null || value != null) return@produceState
        val req = coil.request.ImageRequest.Builder(ctx).data(url).size(coil.size.Size(200, 200)).precision(coil.size.Precision.INEXACT).allowRgb565(true)
            .memoryCacheKey(url).crossfade(false).build()
        val r = ctx.imageLoader.execute(req)
        if (r is coil.request.SuccessResult) value = r.drawable.toBitmap().asImageBitmap()
    }
    bmp?.let { Image(it, null, contentScale = ContentScale.Fit, modifier = modifier) }
}
