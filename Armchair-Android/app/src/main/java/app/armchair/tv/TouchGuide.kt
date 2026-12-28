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
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import coil.compose.AsyncImage
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import java.text.SimpleDateFormat
import java.util.Calendar
import java.util.Locale

private const val HALF_HOUR = 1_800_000L
private const val DAY = 86_400_000L

private fun midnight(t: Long): Long =
    Calendar.getInstance().apply { timeInMillis = t; set(Calendar.HOUR_OF_DAY, 0); set(Calendar.MINUTE, 0); set(Calendar.SECOND, 0); set(Calendar.MILLISECOND, 0) }.timeInMillis

/** The guide on a phone or tablet: first the channel groups, then the timeline of the one you tapped. Back goes one step up. */
@Composable
fun TouchGuide(m: AppModel) = WithFs {
    BackHandler { if (m.tGuide >= 2) m.tGuide = 1 else { m.tGuide = 0; m.tTab = "home" } }
    Column(Modifier.fillMaxSize().background(Th.bg)) {
        Box(Modifier.weight(1f).fillMaxWidth()) { if (m.tGuide >= 2) GuideGrid(m) else GuideGroups(m) }
        BottomNav("guide") { id -> if (id == "guide") { m.tGuide = 1 } else { m.tGuide = 0; m.tTab = id } }
    }
}

@Composable
private fun GuideGroups(m: AppModel) {
    val fs = LocalFs.current
    val groups = liveEntries(m)
    Column(Modifier.fillMaxSize().background(Th.bg)) {
        BackRow("TV guide") { m.tGuide = 0; m.tTab = "home" }
        Text("Channel groups", color = Th.accent, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold, modifier = Modifier.padding(start = fs, top = fs * 0.3f, bottom = fs * 0.5f))
        if (m.epg == null) Text(m.epgStatus.ifEmpty { "The guide is not loaded yet" }, color = Th.muted, fontSize = fsp(0.9f), modifier = Modifier.padding(horizontal = fs, vertical = fs * 0.3f))
        LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(horizontal = fs, vertical = fs * 0.3f), verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
            items(groups.size) { i ->
                val g = groups[i]
                Box(Modifier.fillMaxWidth().height(fs * 3.4f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(Th.surface)
                    .clickable { if (g != null && g.startsWith(AppModel.G_CODE)) m.toggleCode(g.removePrefix(AppModel.G_CODE)) else { m.tGuideGroup = g; m.tGuide = 2 } }.padding(horizontal = fs), contentAlignment = Alignment.CenterStart) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        val head = g != null && g.startsWith(AppModel.G_CODE)
                        Text(sym(liveLabel(m, g, true)), color = Th.text, fontSize = fsp(1.05f), fontWeight = if (head) FontWeight.Bold else FontWeight.Normal, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                        if (head) Text(liveCount(m, g), color = Th.muted, fontSize = fsp(0.9f))
                        else Text("\u203A", color = Th.muted, fontSize = fsp(1.4f))
                    }
                }
            }
        }
    }
}

/** Channels down the left, time across the top; drag sideways to move through the day (every row moves together) and up and down for more channels. */
@Composable
private fun GuideGrid(m: AppModel) {
    val fs = LocalFs.current
    val g = m.tGuideGroup
    val chans = remember(m.channels, g, m.favLists, m.hidden) { m.channelsFor(g, "").filter { !it.vod } }
    val epg = m.epg
    var day by rememberSaveable { mutableIntStateOf(0) }
    val hourKey = m.now / HALF_HOUR
    val winStart = remember(day, hourKey) { if (day == 0) (m.now - HALF_HOUR) / (2 * HALF_HOUR) * (2 * HALF_HOUR) else midnight(m.now) + day * DAY }
    val winEnd = winStart + DAY
    val days = remember(epg, chans) {
        val last = if (epg == null) 0L else chans.take(150).maxOfOrNull { epg.list(it).lastOrNull()?.stop ?: 0L } ?: 0L
        if (last <= 0L) 0 else ((last - midnight(System.currentTimeMillis())) / DAY).toInt().coerceIn(0, 6)
    }
    val dpm = fs * 0.2f                       // width of one minute
    val totalW = dpm * (DAY / 60_000L).toFloat()
    val chanW = fs * 8.5f
    val rowH = fs * 3.6f
    val hs = rememberScrollState()
    val scope = rememberCoroutineScope()
    val density = LocalDensity.current.density
    fun px(ms: Long): Int = (dpm.value * (ms / 60_000f) * density).toInt().coerceAtLeast(0)
    LaunchedEffect(day, winStart) { snapshotFlow { hs.maxValue }.first { it > 0 }; hs.scrollTo(if (day == 0) px(maxOf(0L, m.now - winStart - 20 * 60_000L)) else 0) }
    var sel by remember { mutableStateOf<Pair<Channel, Programme>?>(null) }
    val hm = remember { SimpleDateFormat("HH:mm", Locale.getDefault()) }
    val dayFmt = remember { SimpleDateFormat("EEE d MMM", Locale.getDefault()) }
    fun dayLabel(d: Int) = when (d) { 0 -> "Today"; 1 -> "Tomorrow"; else -> dayFmt.format(midnight(m.now) + d * DAY + 3_600_000L) }
    val title = when (g) { null -> "All channels"; AppModel.G_FAV -> "★ Favourites"; else -> g }

    Box(Modifier.fillMaxSize().background(Th.bg)) {
        Column(Modifier.fillMaxSize()) {
            BackRow(title) { m.tGuide = 1 }
            Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()).padding(horizontal = fs, vertical = fs * 0.3f), horizontalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
                for (d in 0..days) Chip(dayLabel(d), day == d) { day = d }
                if (day == 0) Chip("Now", false) { scope.launch { hs.animateScrollTo(px(maxOf(0L, m.now - winStart - 20 * 60_000L))) } }
            }
            // time header
            Row(Modifier.fillMaxWidth().height(fs * 2.6f).background(Th.surface), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.width(chanW).padding(start = fs * 0.6f)) { Text(dayFmt.format(winStart), color = Th.text, fontSize = fsp(0.8f), fontWeight = FontWeight.Bold, maxLines = 1) }
                Box(Modifier.weight(1f).fillMaxHeight().horizontalScroll(hs)) {
                    Box(Modifier.width(totalW).fillMaxHeight()) {
                        for (i in 0 until (DAY / HALF_HOUR).toInt()) {
                            Text(hm.format(winStart + i * HALF_HOUR), color = Th.text2, fontSize = fsp(0.8f), maxLines = 1,
                                modifier = Modifier.offset(x = dpm * (i * 30f) + fs * 0.3f).align(Alignment.CenterStart))
                        }
                    }
                }
            }
            if (epg == null) Text(m.epgStatus.ifEmpty { "The guide is not loaded yet" }, color = Th.muted, fontSize = fsp(0.95f), modifier = Modifier.padding(fs))
            if (chans.isEmpty()) Text("No channels here", color = Th.muted, fontSize = fsp(0.95f), modifier = Modifier.padding(fs))
            LazyColumn(Modifier.weight(1f).fillMaxWidth(), contentPadding = PaddingValues(bottom = fs * 2f), verticalArrangement = Arrangement.spacedBy(fs * 0.12f)) {
                items(chans) { c ->
                    val vis = remember(epg, c, winStart) { epg?.list(c).orEmpty().filter { it.stop > winStart && it.start < winEnd } }
                    Row(Modifier.fillMaxWidth().height(rowH)) {
                        Row(Modifier.width(chanW).fillMaxHeight().background(Th.surface).clickable { m.playFrom(c, chans) }.padding(horizontal = fs * 0.4f), verticalAlignment = Alignment.CenterVertically) {
                            Box(Modifier.size(fs * 2.2f).clip(RoundedCornerShape(fs * 0.3f)).background(Th.field), contentAlignment = Alignment.Center) {
                                if (c.logo != null) AsyncImage(c.logo, null, contentScale = ContentScale.Fit, modifier = Modifier.fillMaxSize().padding(fs * 0.15f))
                            }
                            Text(c.name, color = Th.text, fontSize = fsp(0.75f), maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(start = fs * 0.4f))
                        }
                        Box(Modifier.weight(1f).fillMaxHeight().horizontalScroll(hs)) {
                            Box(Modifier.width(totalW).fillMaxHeight()) {
                                // no programme information: the whole strip still plays the channel when tapped
                                if (vis.isEmpty()) Box(Modifier.fillMaxSize().clip(RoundedCornerShape(fs * 0.3f)).background(Th.surface).clickable { m.playFrom(c, chans) }.padding(start = fs * 0.6f), contentAlignment = Alignment.CenterStart) {
                                    Text("No guide for this channel", color = Th.muted, fontSize = fsp(0.8f))
                                }
                                for (p in vis) {
                                    val s = maxOf(p.start, winStart); val e = minOf(p.stop, winEnd)
                                    val live = p.start <= m.now && m.now < p.stop
                                    Box(Modifier.offset(x = dpm * ((s - winStart) / 60_000f)).width((dpm * ((e - s) / 60_000f) - fs * 0.15f).coerceAtLeast(2.dp)).fillMaxHeight()
                                        .clip(RoundedCornerShape(fs * 0.3f)).background(if (live) Th.accent.copy(alpha = 0.3f) else Th.surface)
                                        .clickable { sel = c to p }.padding(horizontal = fs * 0.5f), contentAlignment = Alignment.CenterStart) {
                                        Text(p.title, color = Th.text, fontSize = fsp(0.85f), maxLines = 1, overflow = TextOverflow.Ellipsis, fontWeight = if (live) FontWeight.Bold else FontWeight.Normal)
                                    }
                                }
                                if (m.now in winStart until winEnd)
                                    Box(Modifier.offset(x = dpm * ((m.now - winStart) / 60_000f)).width(fs * 0.12f).fillMaxHeight().background(Th.accent))
                            }
                        }
                    }
                }
            }
        }
        // a programme's details
        sel?.let { (c, p) ->
            Box(Modifier.fillMaxSize().background(Color(0x66000000)).clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { sel = null })
            Column(Modifier.align(Alignment.BottomCenter).fillMaxWidth().clip(RoundedCornerShape(topStart = fs, topEnd = fs)).background(Th.popup)
                .clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { }.padding(fs * 1.2f)) {
                Text(p.title, color = Th.text, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
                Text("${hm.format(p.start)} – ${hm.format(p.stop)}   ${c.name}", color = Th.accent, fontSize = fsp(0.95f), maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = fs * 0.2f))
                if (p.desc.isNotBlank()) Text(p.desc, color = Th.text2, fontSize = fsp(0.95f), maxLines = 6, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(top = fs * 0.6f))
                Row(Modifier.padding(top = fs), horizontalArrangement = Arrangement.spacedBy(fs * 0.6f)) {
                    TButton("Watch channel", true) { sel = null; m.playFrom(c, chans) }
                    TButton("Close", false) { sel = null }
                }
            }
        }
    }
}
