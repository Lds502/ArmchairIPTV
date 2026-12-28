package app.armchair.tv

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import coil.compose.AsyncImage
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

private val T_IDS = listOf("all", "channels", "movies", "shows", "epg")
private val T_NAMES = listOf("All", "Channels", "Movies", "Shows", "Guide")
private val T_SECTION = mapOf("channels" to "Channels", "movies" to "Movies", "shows" to "Shows", "epg" to "On the guide")

/** type: head, row, more, recent or clear. */
private class TRes(val type: String, val kind: String, val index: Int, val icon: String?, val title: String, val sub: String, val tall: Boolean = false)

/** Search for a phone or tablet: a rounded box with the keyboard up, filter chips, and results as tappable rows with their pictures. */
@Composable
fun TouchSearch(m: AppModel) = WithFs {
    val fs = LocalFs.current
    var q by remember { mutableStateOf("") }
    var dq by remember { mutableStateOf("") }
    var scope by remember { mutableIntStateOf(0) }
    val kind = T_IDS[scope]
    val single = scope != 0
    val searching = dq.trim().length >= 2
    val fr = remember { FocusRequester() }
    val kb = androidx.compose.ui.platform.LocalSoftwareKeyboardController.current
    LaunchedEffect(Unit) { m.warmSearch(); try { fr.requestFocus(); kb?.show() } catch (_: Throwable) {} }
    LaunchedEffect(q) { delay(if (Th.lowEnd) 600L else 350L); dq = q }
    BackHandler { if (q.isNotEmpty()) { m.addSearch(q); q = ""; dq = "" } else m.searchOpen = false }

    var channels by remember { mutableStateOf<List<Channel>>(emptyList()) }
    var guide by remember { mutableStateOf<List<Pair<Channel, Programme>>>(emptyList()) }
    LaunchedEffect(dq, m.channels, scope) {
        if (!searching || (scope != 0 && kind != "channels")) { channels = emptyList(); return@LaunchedEffect }
        channels = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Default) { m.searchChannels(dq, if (single) 200 else 40) { isActive } }
    }
    LaunchedEffect(dq, m.epg, scope) {
        if (!searching || (scope != 0 && kind != "epg")) { guide = emptyList(); return@LaunchedEffect }
        guide = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Default) { (m.epg?.search(dq, m.channels, System.currentTimeMillis(), if (single) 200 else 60) { isActive }).orEmpty() }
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

    val now = System.currentTimeMillis()
    val rows = remember(channels, guide, movies, shows, pendM, pendS, scope, searching, m.recentSearches) {
        val out = ArrayList<TRes>()
        if (!searching) {
            val rs = m.recentSearches
            if (rs.isNotEmpty()) {
                out += TRes("head", "recent", -1, null, "Previous searches", "")
                rs.forEachIndexed { i, t -> out += TRes("recent", "recent", i, null, t, "") }
                out += TRes("clear", "clear", -1, null, "Clear previous searches", "")
            }
            return@remember out
        }
        val kinds = if (scope == 0) listOf("channels", "movies", "shows", "epg") else listOf(kind)
        val dayFmt = SimpleDateFormat("EEE", Locale.getDefault())
        for (k in kinds) {
            val count = when (k) { "channels" -> channels.size; "movies" -> movies.size; "shows" -> shows.size; else -> guide.size }
            val pending = (k == "movies" && pendM) || (k == "shows" && pendS)
            val shown = if (scope == 0) minOf(count, 4) else count
            if (scope == 0) out += TRes("head", k, -1, null, T_SECTION.getValue(k), if (pending) "searching…" else if (count > 0) "$count" else "none found")
            else if (count == 0) out += TRes("head", k, -1, null, if (pending) "Searching…" else "Nothing found", "")
            for (i in 0 until shown) when (k) {
                "channels" -> { val c = channels[i]; val on = m.epg?.now(c, now)?.title
                    out += TRes("row", k, i, c.logo, (if (c.num > 0) "${c.num}   " else "") + c.name, if (on != null) "On now: $on" else "") }
                "movies" -> { val v = movies[i]; out += TRes("row", k, i, v.icon, m.vodName(v.name), listOf(v.year, if (m.rated(v).isNotBlank()) "★ ${m.rated(v)}" else "").filter { it.isNotBlank() }.joinToString("   "), true) }
                "shows" -> { val v = shows[i]; out += TRes("row", k, i, v.icon, m.vodName(v.name), listOf(v.year, if (m.rated(v).isNotBlank()) "★ ${m.rated(v)}" else "").filter { it.isNotBlank() }.joinToString("   "), true) }
                else -> { val (c, p) = guide[i]
                    val day = if (p.start <= now && now < p.stop) "On now" else dayFmt.format(Date(p.start))
                    out += TRes("row", k, i, c.logo, p.title, "${c.name}  •  $day ${clock(p.start)} - ${clock(p.stop)}") }
            }
            if (count > shown) out += TRes("more", k, -1, null, "See all ${count} ${T_SECTION.getValue(k).lowercase()}", "")
        }
        out
    }

    fun choose(r: TRes) {
        try { kb?.hide() } catch (_: Throwable) {}
        when (r.type) {
            "recent" -> { val t = m.recentSearches.getOrNull(r.index) ?: return; q = t; dq = t }
            "clear" -> m.clearSearches()
            "more" -> scope = T_IDS.indexOf(r.kind).coerceAtLeast(0)
            "row" -> {
                if (dq.trim().length >= 2) m.addSearch(dq)
                when (r.kind) {
                    "channels" -> { m.searchOpen = false; m.playFrom(channels[r.index], channels) }
                    "epg" -> { val (c, p) = guide[r.index]; m.searchOpen = false
                        if (p.start < System.currentTimeMillis() - 60_000L && c.archiveDays > 0) m.playCatchup(c, listOf(c), p.start) else m.playFrom(c, listOf(c)) }
                    "movies" -> { m.searchOpen = false; m.openMovie(movies[r.index]) }
                    "shows" -> { m.searchOpen = false; m.openEpisodes(shows[r.index]) }
                }
            }
        }
    }

    Column(Modifier.fillMaxSize().background(Th.bg)) {
        // the box
        Row(Modifier.fillMaxWidth().background(Th.surface).padding(horizontal = fs, vertical = fs * 0.7f), verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(fs * 3f).clip(RoundedCornerShape(50)).clickable { m.searchOpen = false }, contentAlignment = Alignment.Center) {
                Text("‹", color = Th.accent, fontSize = fsp(2.4f), fontWeight = FontWeight.Bold)
            }
            Row(Modifier.weight(1f).height(fs * 3.4f).clip(RoundedCornerShape(50)).background(Th.field).padding(horizontal = fs * 1.2f), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.weight(1f), contentAlignment = Alignment.CenterStart) {
                    if (q.isEmpty()) Text("Search channels, films, shows, guide", color = Th.faint, fontSize = fsp(1.05f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                    BasicTextField(q, { q = it }, singleLine = true, modifier = Modifier.fillMaxWidth().focusRequester(fr),
                        textStyle = TextStyle(color = Th.text, fontSize = fsp(1.15f)), cursorBrush = SolidColor(Th.accent),
                        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
                        keyboardActions = KeyboardActions(onSearch = { dq = q; if (q.isNotBlank()) m.addSearch(q); try { kb?.hide() } catch (_: Throwable) {} }))
                }
                if (q.isNotEmpty()) Box(Modifier.size(fs * 2.4f).clip(RoundedCornerShape(50)).clickable { q = ""; dq = ""; try { fr.requestFocus(); kb?.show() } catch (_: Throwable) {} }, contentAlignment = Alignment.Center) {
                    Text("✕", color = Th.muted, fontSize = fsp(1f))
                }
            }
        }
        // what to search
        Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(horizontal = fs, vertical = fs * 0.6f), horizontalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
            for ((i, n) in T_NAMES.withIndex()) Chip(n, scope == i) { scope = i }
        }
        if (!searching && rows.isEmpty())
            Text(if (q.isEmpty()) "Type at least two letters." else "Keep typing…", color = Th.muted, fontSize = fsp(1f), modifier = Modifier.padding(fs * 1.2f))
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(bottom = fs * 3f)) {
            items(rows) { r ->
                when (r.type) {
                    "head" -> Row(Modifier.fillMaxWidth().padding(start = fs * 1.2f, end = fs * 1.2f, top = fs * 1.1f, bottom = fs * 0.4f), verticalAlignment = Alignment.CenterVertically) {
                        Text(r.title.uppercase(), color = Th.accent, fontSize = fsp(0.85f), fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
                        if (r.sub.isNotEmpty()) Text(r.sub, color = Th.muted, fontSize = fsp(0.85f))
                    }
                    "more" -> Box(Modifier.fillMaxWidth().height(fs * 3.4f).clickable { choose(r) }.padding(horizontal = fs * 1.2f), contentAlignment = Alignment.CenterStart) {
                        Text(r.title, color = Th.accent, fontSize = fsp(1f), fontWeight = FontWeight.Bold)
                    }
                    "clear" -> Box(Modifier.fillMaxWidth().height(fs * 3.4f).clickable { choose(r) }.padding(horizontal = fs * 1.2f), contentAlignment = Alignment.CenterStart) {
                        Text(r.title, color = Th.muted, fontSize = fsp(0.95f))
                    }
                    "recent" -> Row(Modifier.fillMaxWidth().height(fs * 3.6f).clickable { choose(r) }.padding(horizontal = fs * 1.2f), verticalAlignment = Alignment.CenterVertically) {
                        Text("↺", color = Th.muted, fontSize = fsp(1.3f), modifier = Modifier.width(fs * 2.4f))
                        Text(r.title, color = Th.text, fontSize = fsp(1.1f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                    else -> Row(Modifier.fillMaxWidth().height(if (r.tall) fs * 6f else fs * 4.4f).clickable { choose(r) }.padding(horizontal = fs * 1.2f, vertical = fs * 0.35f), verticalAlignment = Alignment.CenterVertically) {
                        if (r.tall) Box(Modifier.fillMaxHeight().aspectRatio(2f / 3f).clip(RoundedCornerShape(fs * 0.4f)).background(Th.field)) {
                            if (!r.icon.isNullOrBlank()) AsyncImage(r.icon.replace("/w342/", "/w185/"), null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                        } else Box(Modifier.size(fs * 3.2f).clip(RoundedCornerShape(fs * 0.4f)).background(Th.field), contentAlignment = Alignment.Center) {
                            if (r.icon != null) AsyncImage(r.icon, null, contentScale = ContentScale.Fit, modifier = Modifier.fillMaxSize().padding(fs * 0.2f))
                        }
                        Column(Modifier.weight(1f).padding(start = fs * 1.1f)) {
                            Text(r.title, color = Th.text, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
                            if (r.sub.isNotEmpty()) Text(sym(r.sub), color = Th.muted, fontSize = fsp(0.9f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                        }
                    }
                }
            }
        }
    }
}
