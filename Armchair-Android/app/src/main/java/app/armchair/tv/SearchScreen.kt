package app.armchair.tv

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.focusable
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.*
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import coil.compose.AsyncImage
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

private val SCOPE_IDS = listOf("all", "channels", "movies", "shows", "epg")
private val SCOPE_NAMES = listOf("All", "Channels", "Movies", "Shows", "Guide")
private val SECTION_NAMES = mapOf("channels" to "Channels", "movies" to "Movies", "shows" to "Shows", "epg" to "On the guide")
private const val ALL_SHOWN = 5

/** One line of the results list: a section header, a result, or a "Show all" button. */
private class SRes(val header: Boolean, val kind: String, val index: Int, val icon: String?, val title: String, val sub: String, val more: Boolean = false)

/**
 * Search, laid out like the desktop app's: one centred column with the box, the scope choices (All, Channels, Movies,
 * Shows, Guide) and the results in sections. Down goes from the box to the scopes to the results, Up goes back,
 * Left / Right on the scopes change what is searched.
 */
@Composable
fun SearchScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val density = LocalDensity.current
    fun px(n: Int) = with(density) { n.toDp() }
    val boxFr = remember { FocusRequester() }
    val keysFr = remember { FocusRequester() }
    var q by remember { mutableStateOf(m.query) }
    var dq by remember { mutableStateOf(m.query) }       // what is searched: the box, a moment after typing stops
    var scope by remember { mutableIntStateOf(0) }
    var zone by remember { mutableIntStateOf(0) }       // 0 the box, 1 the scopes, 2 the results
    var cur by remember { mutableIntStateOf(-1) }
    val kind = SCOPE_IDS[scope]
    val single = scope != 0
    val searching = dq.trim().length >= 2
    val now = System.currentTimeMillis()

    LaunchedEffect(Unit) { m.warmSearch(); boxFr.requestFocus() }
    LaunchedEffect(q) { delay(if (Th.lowEnd) 600L else 350L); dq = q }
    // Where the keys go follows the zone. The on-screen keyboard is another window: when it closes, the app's window gets focus back and the
    // focus inside it can be gone, so every key is lost until Back. So the focus is put back whenever the window regains it or the screen loses it.
    val view = androidx.compose.ui.platform.LocalView.current
    var winFocus by remember { mutableStateOf(true) }
    var hasFocus by remember { mutableStateOf(false) }
    var fieldFocus by remember { mutableStateOf(false) }      // the text field itself has the keys (not only the screen around it)
    DisposableEffect(view) {
        val l = android.view.ViewTreeObserver.OnWindowFocusChangeListener { winFocus = it }
        view.viewTreeObserver.addOnWindowFocusChangeListener(l)
        onDispose { view.viewTreeObserver.removeOnWindowFocusChangeListener(l) }
    }
    val kb = androidx.compose.ui.platform.LocalSoftwareKeyboardController.current
    LaunchedEffect(zone) {
        if (zone != 0) { try { kb?.hide() } catch (_: Throwable) {} }      // leaving the box: the keyboard must not stay up and keep the arrow keys
    }
    LaunchedEffect(zone, winFocus, hasFocus) {
        if (!winFocus) return@LaunchedEffect
        if (!hasFocus) delay(80)
        try { if (zone == 0) boxFr.requestFocus() else keysFr.requestFocus() } catch (_: Throwable) { }
    }
    // Back with something typed clears it (and keeps it as a previous search); Back on an empty box leaves Search
    BackHandler {
        if (q.isNotEmpty()) { m.addSearch(q); q = ""; dq = ""; m.query = ""; zone = 0; cur = -1 }
        else { m.query = ""; m.searchOpen = false }
    }

    // the quick ones are worked out here; movies and shows come from the provider's whole list, so they arrive a moment later
    // Both are worked out off the main thread (a play-list holds tens of thousands of channels and the guide a million programmes), and a newer
    // search ends an older one: the keyboard never waits for either.
    var channels by remember { mutableStateOf<List<Channel>>(emptyList()) }
    var guide by remember { mutableStateOf<List<Pair<Channel, Programme>>>(emptyList()) }
    LaunchedEffect(dq, m.channels, scope) {
        if (!searching || (scope != 0 && kind != "channels")) { channels = emptyList(); return@LaunchedEffect }
        val r = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Default) { m.searchChannels(dq, if (single) 200 else 40) { isActive } }
        channels = r
    }
    LaunchedEffect(dq, m.epg, scope) {
        if (!searching || (scope != 0 && kind != "epg")) { guide = emptyList(); return@LaunchedEffect }
        val r = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Default) { (m.epg?.search(dq, m.channels, System.currentTimeMillis(), if (single) 200 else 60) { isActive }).orEmpty() }
        guide = r
    }
    var movies by remember { mutableStateOf<List<VodItem>>(emptyList()) }
    var shows by remember { mutableStateOf<List<VodItem>>(emptyList()) }
    var pendM by remember { mutableStateOf(false) }
    var pendS by remember { mutableStateOf(false) }
    LaunchedEffect(dq, scope) {
        if (!searching || (scope != 0 && kind != "movies")) { movies = emptyList(); pendM = false } else { pendM = true; movies = m.searchVod("movie", dq, if (single) 200 else 40); pendM = false }
    }
    LaunchedEffect(dq, scope) {
        if (!searching || (scope != 0 && kind != "shows")) { shows = emptyList(); pendS = false } else { pendS = true; shows = m.searchVod("series", dq, if (single) 200 else 40); pendS = false }
    }

    val rows = remember(channels, guide, movies, shows, pendM, pendS, scope, searching, m.recentSearches) {
        val out = ArrayList<SRes>()
        if (!searching) {
            // nothing typed yet: what was searched for before
            val rs = m.recentSearches
            if (rs.isNotEmpty()) {
                out += SRes(true, "recent", -1, null, "Previous searches", "${rs.size}")
                rs.forEachIndexed { i, t -> out += SRes(false, "recent", i, null, t, "") }
                out += SRes(false, "clearsearch", -2, null, "Clear previous searches", "", more = true)
            }
            return@remember out
        }
        val kinds = if (scope == 0) listOf("channels", "movies", "shows", "epg") else listOf(kind)
        val whenFmt = SimpleDateFormat("EEE", Locale.getDefault())
        for (k in kinds) {
            val count = when (k) { "channels" -> channels.size; "movies" -> movies.size; "shows" -> shows.size; else -> guide.size }
            val pending = (k == "movies" && pendM) || (k == "shows" && pendS)
            val shown = if (scope == 0) minOf(count, ALL_SHOWN) else count
            out += SRes(true, k, -1, null, SECTION_NAMES.getValue(k), if (pending) "searching..." else if (count > 0) "$count" else "none found")
            for (i in 0 until shown) when (k) {
                "channels" -> { val c = channels[i]; val on = m.epg?.now(c, now)?.title
                    out += SRes(false, k, i, c.logo, (if (c.num > 0) "${c.num}   " else "") + c.name, if (on != null) "On now: $on" else "") }
                "movies" -> { val v = movies[i]; out += SRes(false, k, i, v.icon, m.vodName(v.name), if (m.rated(v).isNotBlank()) "★ ${m.rated(v)}" else "") }
                "shows" -> { val v = shows[i]; out += SRes(false, k, i, v.icon, m.vodName(v.name), if (m.rated(v).isNotBlank()) "★ ${m.rated(v)}" else "") }
                else -> { val (c, p) = guide[i]
                    val day = if (p.start <= now && now < p.stop) "On now" else whenFmt.format(Date(p.start))
                    out += SRes(false, k, i, c.logo, p.title, "${c.name}   •   $day ${clock(p.start)} - ${clock(p.stop)}") }
            }
            if (count > shown) out += SRes(false, k, -2, null, "Show all ${SECTION_NAMES.getValue(k).lowercase()}", "", more = true)
        }
        out
    }
    LaunchedEffect(rows.size) { if (cur >= rows.size) { cur = -1; if (zone == 2) zone = 1 } }      // the list changed under the selection: back to the buttons, not nowhere

    fun next(d: Int) {
        var i = cur
        while (true) {
            i += d
            if (i < 0) { zone = 1; cur = -1; return }
            if (i >= rows.size) return
            if (!rows[i].header) { zone = 2; cur = i; return }
        }
    }
    fun choose() {
        val r = rows.getOrNull(cur) ?: return
        if (r.header) return
        if (r.kind == "recent") { val t = m.recentSearches.getOrNull(r.index) ?: return; q = t; dq = t; m.query = t; zone = 0; cur = -1; return }
        if (r.kind == "clearsearch") { m.clearSearches(); cur = -1; zone = 0; return }
        if (dq.trim().length >= 2) m.addSearch(dq)      // a result was picked: that search is worth keeping
        if (r.more) { scope = SCOPE_IDS.indexOf(r.kind).coerceAtLeast(0); cur = -1; return }
        when (r.kind) {
            "channels" -> { m.searchOpen = false; m.playFrom(channels[r.index], channels) }
            "epg" -> { val (c, p) = guide[r.index]; m.searchOpen = false
                // a programme that has already started plays from its start when the provider keeps a catch-up archive
                if (p.start < System.currentTimeMillis() - 60_000L && c.archiveDays > 0) m.playCatchup(c, listOf(c), p.start) else m.playFrom(c, listOf(c)) }
            "movies" -> { m.searchOpen = false; m.openMovie(movies[r.index]) }
            "shows" -> { m.searchOpen = false; m.openEpisodes(shows[r.index]) }
        }
    }

    val colW = minOf(fs * 40f, LocalConfigWidth() * 0.88f)
    val rowH = fs * 4.2f
    val ls = rememberLazyListState()
    LaunchedEffect(cur) {
        if (cur < 0) return@LaunchedEffect
        val vis = ls.layoutInfo.visibleItemsInfo
        if (vis.isEmpty()) return@LaunchedEffect
        if (cur <= vis.first().index) ls.scrollToItem(cur)
        else if (cur >= vis.last().index) ls.scrollToItem((cur - (vis.size - 2)).coerceAtLeast(0))
    }

    Box(Modifier.fillMaxSize().background(Th.bg).focusRequester(keysFr).onFocusChanged { hasFocus = it.hasFocus }.focusable().onPreviewKeyEvent { e ->
        // In the box. The text field handles its own keys when it has them; when the screen around it holds the focus instead (the request for
        // the field can miss as the screen opens), Down still has to reach the buttons, and OK has to give the field the keys and the keyboard.
        if (zone == 0 && e.type == KeyEventType.KeyDown) {
            if (e.key == Key.DirectionDown) { zone = 1; return@onPreviewKeyEvent true }
            if (!fieldFocus && (e.key == Key.DirectionCenter || e.key == Key.Enter || e.key == Key.NumPadEnter)) {
                try { boxFr.requestFocus() } catch (_: Throwable) {}
                kb?.show(); return@onPreviewKeyEvent true
            }
        }
        if (zone == 0 || e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
        when {
            zone == 1 && e.key == Key.DirectionLeft -> { scope = (scope - 1).coerceAtLeast(0); cur = -1; true }
            zone == 1 && e.key == Key.DirectionRight -> { scope = (scope + 1).coerceAtMost(SCOPE_IDS.size - 1); cur = -1; true }
            zone == 1 && e.key == Key.DirectionUp -> { zone = 0; cur = -1; true }
            zone == 1 && e.key == Key.DirectionDown -> { next(1); true }
            zone == 2 && e.key == Key.DirectionUp -> { next(-1); true }
            zone == 2 && e.key == Key.DirectionDown -> { next(1); true }
            zone == 2 && e.key == Key.PageUp -> { repeat(6) { next(-1) }; true }
            zone == 2 && e.key == Key.PageDown -> { repeat(6) { next(1) }; true }
            zone == 2 && (e.key == Key.Enter || e.key == Key.NumPadEnter || e.key == Key.DirectionCenter) -> { choose(); true }
            else -> false
        }
    }) {
        Column(Modifier.align(Alignment.TopCenter).padding(top = maxOf(fs, LocalConfigHeight() * 0.07f), bottom = fs).width(colW), verticalArrangement = Arrangement.spacedBy(fs * 0.4f)) {
            Text("Search", color = Th.text, fontSize = fsp(1.9f), fontWeight = FontWeight.Bold)
            val shape = RoundedCornerShape(fs * Th.cr * 0.5f)
            Box(Modifier.fillMaxWidth().height(fs * 2.8f).clip(shape).background(Th.field)
                .border(if (zone == 0) px(3) else px(1), if (zone == 0) Th.accent else Th.line, shape), contentAlignment = Alignment.CenterStart) {
                if (q.isEmpty()) Text("A channel, movie, show or programme",
                    color = Th.faint, fontSize = fsp(1.1f), modifier = Modifier.padding(start = fs * 1.2f))
                BasicTextField(q, { q = it; m.query = it }, singleLine = true,
                    keyboardOptions = androidx.compose.foundation.text.KeyboardOptions(imeAction = androidx.compose.ui.text.input.ImeAction.Search),
                    keyboardActions = androidx.compose.foundation.text.KeyboardActions(onSearch = { dq = q; m.addSearch(q); try { kb?.hide() } catch (_: Throwable) {}; zone = 1 }),      // the keyboard's own Search / Next key: searches, closes it, and moves on to the buttons
                    modifier = Modifier.fillMaxWidth().padding(horizontal = fs * 1.2f).focusRequester(boxFr).onFocusChanged { fieldFocus = it.isFocused }.onPreviewKeyEvent { e ->
                        if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
                        when (e.key) {
                            Key.DirectionDown -> { zone = 1; true }
                            Key.Enter, Key.NumPadEnter -> { dq = q; m.addSearch(q); true }
                            else -> false
                        }
                    },
                    textStyle = TextStyle(color = Th.text, fontSize = fsp(1.25f)), cursorBrush = SolidColor(Th.accent))
            }
            Row(horizontalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
                SCOPE_NAMES.forEachIndexed { i, name ->
                    val picked = i == scope
                    val here = picked && zone == 1
                    val pill = RoundedCornerShape(50)
                    Box(Modifier.height(fs * 2.2f).clip(pill)
                        .background(if (here) Th.accent else if (picked) Th.surface else Color.Transparent)
                        .border(if (picked && !here) px(2) else px(1), if (picked) Th.accent else Th.line, pill)
                        .clickable { scope = i; cur = -1 }.padding(horizontal = fs), contentAlignment = Alignment.Center) {
                        Text(name, fontSize = fsp(0.95f), fontWeight = if (picked) FontWeight.Bold else FontWeight.Normal,
                            color = if (here) Th.bg else if (picked) Th.text else Th.muted)
                    }
                }
            }
            Spacer(Modifier.height(fs * 0.1f))
            LazyColumn(Modifier.fillMaxWidth().weight(1f), state = ls, verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
                itemsIndexed(rows) { i, r ->
                    val here = i == cur
                    if (r.header) {
                        Box(Modifier.fillMaxWidth().height(fs * 3.2f)) {
                            Box(Modifier.align(Alignment.BottomStart).fillMaxWidth().height(fs * 2f)) {
                                Text(r.title, color = Th.accent, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold, modifier = Modifier.align(Alignment.CenterStart).padding(start = fs * 0.3f))
                                Text(sym(r.sub), color = Th.muted, fontSize = fsp(0.9f), modifier = Modifier.align(Alignment.CenterEnd).padding(end = fs * 0.3f))
                                Box(Modifier.align(Alignment.BottomStart).fillMaxWidth().height(px(2)).background(Th.accent.copy(alpha = 0.55f)))
                            }
                        }
                    } else if (r.more) {
                        val s = RoundedCornerShape(fs * Th.cr * 0.5f)
                        Box(Modifier.fillMaxWidth().height(rowH * 0.7f).clip(s).background(if (here) Th.accent else Color.Transparent)
                            .then(if (here) Modifier else Modifier.border(px(1), Th.line, s))
                            .clickable { cur = i; zone = 2; choose() }, contentAlignment = Alignment.Center) {
                            Text(r.title + "   ›", color = if (here) Th.bg else Th.accent, fontSize = fsp(1f), fontWeight = FontWeight.Bold)
                        }
                    } else {
                        val poster = r.kind == "movies" || r.kind == "shows"
                        Row(Modifier.fillMaxWidth().height(rowH).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.surface)
                            .clickable { cur = i; zone = 2; choose() }.padding(start = fs * 0.6f), verticalAlignment = Alignment.CenterVertically) {
                            val artH = rowH - fs * 0.7f
                            Box(Modifier.height(artH).width(if (poster) artH * 0.68f else artH * 1.3f).clip(RoundedCornerShape(fs * Th.cr * 0.25f))
                                .background(if (here) Color(0x38FFFFFF) else Th.field), contentAlignment = Alignment.Center) {
                                Text(r.title.replace(Regex("^[0-9]+\\s*"), "").take(1), color = if (here) Th.bg else Th.faint, fontSize = fsp(1.6f), fontWeight = FontWeight.Bold)
                                if (!r.icon.isNullOrBlank()) AsyncImage(r.icon, null, contentScale = if (poster) ContentScale.Crop else ContentScale.Fit,
                                    modifier = Modifier.fillMaxSize().then(if (poster) Modifier else Modifier.padding(artH * 0.08f)))
                            }
                            Column(Modifier.weight(1f).padding(start = fs * 0.9f, end = fs * 1.2f)) {
                                Text(r.title, color = if (here) Th.bg else Th.text, fontSize = fsp(1.25f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                if (r.sub.isNotEmpty()) Text(sym(r.sub), color = if (here) Th.bg else Th.muted, fontSize = fsp(0.85f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun LocalConfigWidth(): androidx.compose.ui.unit.Dp = androidx.compose.ui.platform.LocalConfiguration.current.screenWidthDp.dp

@Composable
private fun LocalConfigHeight(): androidx.compose.ui.unit.Dp = androidx.compose.ui.platform.LocalConfiguration.current.screenHeightDp.dp
