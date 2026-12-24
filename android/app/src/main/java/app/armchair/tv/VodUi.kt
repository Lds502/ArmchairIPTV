@file:OptIn(androidx.compose.foundation.ExperimentalFoundationApi::class)
package app.armchair.tv

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.basicMarquee
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.itemsIndexed
import androidx.compose.foundation.lazy.grid.rememberLazyGridState
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInParent
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.*
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import coil.compose.AsyncImage
import kotlinx.coroutines.delay

/** How many poster columns fit: whole columns of 8.4 fs, widened to fill the row. */
fun vodColumns(w: Dp, fs: Dp, list: Boolean = false): Int = if (list) 1 else ((w - fs * 2.4f) / (fs * Th.posterW)).toInt().coerceAtLeast(1)

/** Movies and shows: details on top, rows of posters below (the desktop app's layout). */
@Composable
fun VodContent(m: AppModel, W: Dp, H: Dp, level: Int) {
    val fs = LocalFs.current
    val listView = m.ui("vodview", "posters") == "list"
    val cols = vodColumns(W, fs, listView)
    val item = m.vodItems.getOrNull(m.vodIdx)
    var detail by remember { mutableStateOf<VodItem?>(null) }
    LaunchedEffect(item?.id, item?.kind) {
        detail = item
        if (item != null && (item.kind == "movie" || m.tmdbOn("info"))) { delay(300); detail = m.detailFor(item) }
    }
    val d = detail ?: item
    // The poster grid always shows whole rows: the row count that fits best is chosen and the Details
    // area gives or takes the little left over, so no row is cut off at the bottom, whatever the poster size.
    val infoF = run {
        if (Th.infoId == "off" || listView) return@run Th.infoFrac
        val cellH0 = ((W - fs * 2.4f) / cols - fs * 0.6f) * 1.5f + fs * 3.0f
        val chrome = fs * 2.2f + (if (m.vodSortable) fs * 2.3f else 0.dp) + fs * 0.4f
        var rows = ((H * (1f - Th.infoFrac) - chrome) / cellH0).let { kotlin.math.round(it).toInt() }.coerceAtLeast(1)
        var f = (H - chrome - cellH0 * rows.toFloat()) / H
        if (f < 0.16f && rows > 1) { rows -= 1; f = (H - chrome - cellH0 * rows.toFloat()) / H }
        f.coerceIn(0.16f, 0.62f)
    }
    val infoY = H * infoF
    val kind = if (m.section == "shows") "series" else "movie"
    val favs = remember(m.vodFavM, m.vodFavS, kind) { m.vodFavIds(kind) }

    if (listView) { VodList(m, W, H, level, d, favs); return }
    Box(Modifier.fillMaxSize()) {
        // the picture keeps its own 16:9 proportions, tucked into the top right corner
        val bdW = W * 0.68f              // two thirds of the width at the picture's own 16:9, not zoomed
        val bdH = bdW * 9f / 16f
        val bdX = W - bdW
        val bdY = 0.dp                  // from the top of the screen
        if (d != null && d.backdrop.isNotBlank() && Th.infoId != "off") {
            AsyncImage(d.backdrop, null, contentScale = ContentScale.Crop, alignment = Alignment.TopCenter, alpha = 0.6f,
                modifier = Modifier.offset(x = bdX, y = bdY).size(bdW, bdH))
            Box(Modifier.offset(x = bdX, y = bdY).size(bdW * 0.7f, bdH).background(Brush.horizontalGradient(listOf(Th.bg, Th.bg.copy(alpha = 0f)))))
            Box(Modifier.offset(x = bdX, y = bdY + bdH * 0.45f).size(bdW, bdH * 0.55f).background(Brush.verticalGradient(listOf(Th.bg.copy(alpha = 0f), Th.bg))))
        }
        // the text wraps before the artwork, which starts further left the larger the info area is
        val infoW = W * 0.62f        // the title; the lines under it wrap earlier, at 40%
        val textW = W * 0.40f
        val dens = androidx.compose.ui.platform.LocalDensity.current
        var plotTop by remember { mutableFloatStateOf(0f) }
        if (d != null && Th.infoId != "off") Column(Modifier.offset(fs * 1.5f, fs * 1.2f).width(infoW), verticalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
            Text(m.vodName(d.name), color = Th.text, fontSize = fsp(2f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
            Row(horizontalArrangement = Arrangement.spacedBy(fs), verticalAlignment = Alignment.CenterVertically) {
                if (d.rating.isNotEmpty()) Box(Modifier.height(fs * 1.6f).clip(RoundedCornerShape(fs * Th.cr * 0.25f)).background(Th.accent).padding(horizontal = fs * 0.4f), contentAlignment = Alignment.Center) {
                    Text(d.rating, color = Th.bg, fontSize = fsp(0.95f))
                }
                Text(listOf(d.year, d.duration, d.genre).filter { it.isNotBlank() }.joinToString("   •   "), color = Th.text2, fontSize = fsp(1.05f), maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            if (d.cast.isNotBlank()) Text("Cast:   ${d.cast}", color = Th.text2, fontSize = fsp(1.15f), maxLines = if (infoF >= 0.5f) 2 else 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.width(textW))
            if (d.director.isNotBlank()) Text("Director:   ${d.director}", color = Th.text2, fontSize = fsp(1.15f), maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.width(textW))
            d.file.ifBlank { d.ext.uppercase() }.takeIf { it.isNotBlank() }?.let { Text("File:   $it", color = Th.accent, fontSize = fsp(0.9f), maxLines = 1, overflow = TextOverflow.Ellipsis) }
            if (d.plot.isNotBlank()) {
                // never nearer than about an inch to the group's name below: fewer lines, cut off with "..."
                val base = if (infoF >= 0.5f) 8 else if (infoF >= 0.4f) 6 else 4
                val room = with(dens) { (infoY - fs * 4f - fs * 1.2f).toPx() } - plotTop
                val lines = (room / (with(dens) { fsp(1.15f).toPx() } * 1.4f)).toInt().coerceIn(1, base)
                Text(d.plot, color = Th.muted, fontSize = fsp(1.15f), maxLines = lines, overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.width(textW).onGloballyPositioned { plotTop = it.positionInParent().y })
            }
        }
        TitleWithCount(m, 1.2f, Modifier.offset(fs * 1.5f, infoY).width(W - fs * 3f))

        val barH = if (m.vodSortable) fs * 2.3f else 0.dp
        if (m.vodSortable) SortBar(m, Modifier.offset(fs * 1.5f, infoY + fs * 2f), level == 0 && m.sortFocus)
        val gridY = infoY + fs * 2.2f + barH
        val gridW = W - fs * 2.4f
        val cellW = gridW / cols
        val cellH = (cellW - fs * 0.6f) * 1.5f + fs * 3.0f      // a whole 2:3 poster, nothing cropped, with its title row
        val gs = rememberLazyGridState()
        // Moving between rows glides: the first row to show is worked out from where it is heading (not from
        // where the scroll has got to), so a new press mid-glide just changes the target. Instant with Animations off.
        var topRow by remember(cols) { mutableIntStateOf(0) }
        LaunchedEffect(m.vodIdx, cols, m.vodItems) {
            val vis = gs.layoutInfo.visibleItemsInfo
            val row = m.vodIdx / cols
            val rh = vis.firstOrNull()?.size?.height ?: 0
            if (rh <= 0) { gs.scrollToItem(row * cols); topRow = row; return@LaunchedEffect }
            val shown = (gs.layoutInfo.viewportSize.height / rh).coerceAtLeast(1)
            if (row < topRow) topRow = row else if (row > topRow + shown - 1) topRow = row - shown + 1
            if (Th.motionFull) gs.animateScrollToItem(topRow * cols) else gs.scrollToItem(topRow * cols)
        }
        if (m.vodItems.isEmpty()) Text(if (m.vodBusy) "Loading…" else m.vodMsg, color = Th.muted, fontSize = fsp(1.2f),
            modifier = Modifier.offset(fs * 1.5f, gridY + fs))
        run {                                   // slim scroll bar: a short thumb means more below
            val r0 = gs.layoutInfo.visibleItemsInfo.firstOrNull()
            if (r0 != null && r0.size.height > 0) {
                val rowsShown = (gs.layoutInfo.viewportSize.height.toFloat() / r0.size.height + 0.02f).toInt().coerceAtLeast(1)
                VodBar(
                    total = ((m.vodItems.size + cols - 1) / cols).toFloat(),
                    first = (gs.firstVisibleItemIndex / cols).toFloat() + gs.firstVisibleItemScrollOffset.toFloat() / r0.size.height,
                    visible = rowsShown.toFloat(),
                    h = cellH * rowsShown.toFloat() - fs * 0.6f, wake = m.vodIdx,
                    modifier = Modifier.offset(fs * 1.2f + gridW + fs * 0.35f, gridY + fs * 0.3f))     // just outside the posters, exactly their height
            }
        }
        LazyVerticalGrid(GridCells.Fixed(cols), Modifier.offset(fs * 1.2f, gridY).size(gridW, H - gridY - fs * 0.4f), state = gs) {
            itemsIndexed(m.vodItems, key = { _, v -> v.kind + v.id }) { i, v ->
                val cur = i == m.vodIdx && level == 0
                Box(Modifier.fillMaxWidth().height(cellH).padding(fs * 0.3f)) {
                    Column(Modifier.fillMaxSize().clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(Th.field)) {
                        Box(Modifier.weight(1f).fillMaxWidth()) {
                            if (v.icon.isNotBlank()) AsyncImage(v.icon, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                            if (v.rating.isNotEmpty()) Box(Modifier.align(Alignment.BottomStart).padding(start = fs * 0.4f, bottom = fs * 0.4f).height(fs * 1.4f)
                                .clip(RoundedCornerShape(fs * Th.cr * 0.25f)).background(Th.accent).padding(horizontal = fs * 0.35f), contentAlignment = Alignment.Center) {
                                Text(v.rating, color = Th.bg, fontSize = fsp(0.8f), fontWeight = FontWeight.Bold)
                            }
                            if (v.id in favs) Text(sym("★"), color = Th.star, fontSize = fsp(1.3f), modifier = Modifier.align(Alignment.TopEnd).padding(fs * 0.3f))
                        }
                        Box(Modifier.fillMaxWidth().height(fs * 2.4f)) {
                            Text(m.vodName(v.name), color = if (cur) Th.text else Th.text2, fontSize = fsp(0.85f), fontWeight = if (cur) FontWeight.Bold else FontWeight.Normal,
                                maxLines = 1, overflow = if (cur && Th.motionFull) TextOverflow.Clip else TextOverflow.Ellipsis,
                                modifier = Modifier.padding(start = fs * 0.5f, end = fs * 0.5f, top = fs * 0.35f)
                                    .then(if (cur && Th.motionFull) Modifier.basicMarquee(iterations = Int.MAX_VALUE, initialDelayMillis = 700, delayMillis = 0, velocity = 45.dp) else Modifier))   // the chosen title scrolls to show all of its name
                        }
                    }
                    if (cur) Box(Modifier.matchParentSize().border(with(androidx.compose.ui.platform.LocalDensity.current) { 6.toDp() }, Th.accent, RoundedCornerShape(fs * Th.cr * 0.4f)))   // 6 px, as on the desktop
                }
            }
        }
        VodContextMenu(m, d, favs, W, H, fs)
        DetailsFull(m, d, W, H, fs)
    }
}

/** The list view: titles with their artwork down the left, the chosen one's backdrop and details on the right. */
@Composable
private fun VodList(m: AppModel, W: Dp, H: Dp, level: Int, d: VodItem?, favs: Set<String>) {
    val fs = LocalFs.current
    val frac = Th.listFrac
    val full = frac >= 1f
    val listW = if (full) W - fs * 2.6f else W * frac
    val paneX = W * (frac + 0.03f)
    val paneW = W * (0.97f - frac) - fs * 1.4f
    val ls = rememberLazyListState()
    // the row's height and the title size are their own settings (the thumbnail follows the row)
    val k = Th.listTextK
    val rowH = fs * Th.listRowH
    val twoLines = rowH >= fs * (2.6f * k + 1.2f)
    // whole rows only: what is left over after the last whole row moves everything down a little
    val top0 = if (m.vodSortable) fs * 7.1f else fs * 4.3f      // where the list starts, below the title (and the sort bar)
    val listH0 = H - top0 - fs * 0.4f
    val step = rowH + fs * 0.25f
    val nRows = ((listH0 + fs * 0.25f) / step).toInt().coerceAtLeast(1)
    val shift = (listH0 - (rowH * nRows.toFloat() + fs * 0.25f * (nRows - 1).toFloat())).coerceAtLeast(0.dp)
    // glides row to row, heading for where it is going rather than where it has got to
    var topIdx by remember { mutableIntStateOf(0) }
    LaunchedEffect(m.vodIdx, m.vodItems) {
        val vis = ls.layoutInfo.visibleItemsInfo
        val rh = vis.firstOrNull()?.size ?: 0
        if (rh <= 0) { ls.scrollToItem(m.vodIdx.coerceAtLeast(0)); topIdx = m.vodIdx.coerceAtLeast(0); return@LaunchedEffect }
        val shown = (ls.layoutInfo.viewportSize.height / rh).coerceAtLeast(1)
        if (m.vodIdx < topIdx) topIdx = m.vodIdx else if (m.vodIdx > topIdx + shown - 1) topIdx = m.vodIdx - shown + 1
        topIdx = topIdx.coerceAtLeast(0)
        if (Th.motionFull) ls.animateScrollToItem(topIdx) else ls.scrollToItem(topIdx)
    }
    Box(Modifier.fillMaxSize()) {
        // details on the right
        // below the sort bar, which can run under the pane's side of the screen
        val paneTop = (if (m.vodSortable) top0 else fs * 1.2f) + (if (m.vodSortable) shift else 0.dp)
        val paneH = H - paneTop - fs
        if (!full) Box(Modifier.offset(paneX, paneTop).size(paneW, paneH).clip(RoundedCornerShape(fs * Th.cr * 0.4f))) {
            val img = d?.backdrop?.ifBlank { d.icon } ?: ""
            if (img.isNotBlank()) AsyncImage(img, null, contentScale = ContentScale.Crop, alignment = Alignment.TopCenter, alpha = 0.9f, modifier = Modifier.fillMaxWidth().height((paneH) * 0.5f))
            Box(Modifier.offset(y = (paneH) * 0.5f - fs * 5f).fillMaxWidth().height(fs * 5f).background(Brush.verticalGradient(listOf(Th.bg.copy(alpha = 0f), Th.bg))))
            if (d != null) Column(Modifier.offset(y = (paneH) * 0.5f + fs * 0.2f).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
                Text(m.vodName(d.name), color = Th.text, fontSize = fsp(1.7f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
                Text(sym((if (d.rating.isNotEmpty()) "★ ${d.rating}    " else "") + listOf(d.year, d.duration, d.genre).filter { it.isNotBlank() }.joinToString("   •   ")),
                    color = Th.text2, fontSize = fsp(1.05f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                if (d.cast.isNotBlank()) Text("Cast:   ${d.cast}", color = Th.text2, fontSize = fsp(0.95f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                d.file.ifBlank { d.ext.uppercase() }.takeIf { it.isNotBlank() }?.let { Text("File:   $it", color = Th.accent, fontSize = fsp(0.9f), maxLines = 1, overflow = TextOverflow.Ellipsis) }
                if (d.plot.isNotBlank()) Text(d.plot, color = Th.muted, fontSize = fsp(0.95f), maxLines = 6, overflow = TextOverflow.Ellipsis)
            }
        }
        TitleWithCount(m, 2f, Modifier.offset(fs * 1.5f, fs * 1.2f).width(listW))   // as large as the poster view's first line, at the same place
        if (m.vodItems.isEmpty()) Text(if (m.vodBusy) "Loading…" else m.vodMsg, color = Th.muted, fontSize = fsp(1.2f), modifier = Modifier.offset(fs * 1.5f, fs * 4f))
        if (m.vodSortable) SortBar(m, Modifier.offset(fs * 1.5f, fs * 4.2f + shift), level == 0 && m.sortFocus)
        run {
            val r0 = ls.layoutInfo.visibleItemsInfo.firstOrNull()
            if (r0 != null && r0.size > 0) {
                val rowsShown = (ls.layoutInfo.viewportSize.height.toFloat() / r0.size + 0.02f).toInt().coerceAtLeast(1)
                VodBar(
                    total = m.vodItems.size.toFloat(),
                    first = ls.firstVisibleItemIndex.toFloat() + ls.firstVisibleItemScrollOffset.toFloat() / r0.size,
                    visible = rowsShown.toFloat(),
                    h = (rowH + fs * 0.25f) * rowsShown.toFloat() - fs * 0.25f, wake = m.vodIdx,
                    modifier = Modifier.offset(fs * 1.2f + listW + fs * 0.35f, top0 + shift))
            }
        }
        LazyColumn(Modifier.offset(fs * 1.2f, top0 + shift).size(listW, listH0 - shift), state = ls, verticalArrangement = Arrangement.spacedBy(fs * 0.25f)) {
            itemsIndexed(m.vodItems, key = { _, v -> v.kind + v.id }) { i, v ->
                val cur = i == m.vodIdx && level == 0
                Box(Modifier.fillMaxWidth().height(rowH)) {
                    Row(Modifier.fillMaxSize().padding(fs * 0.15f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (cur) Th.cellHi else Color.Transparent).padding(horizontal = fs * 0.4f, vertical = fs * 0.3f),
                        verticalAlignment = Alignment.CenterVertically) {
                        Box(Modifier.fillMaxHeight().aspectRatio(2f / 3f).clip(RoundedCornerShape(fs * Th.cr * 0.25f)).background(Th.field)) {
                            if (v.icon.isNotBlank()) AsyncImage(v.icon, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                        }
                        Column(Modifier.padding(start = fs * 0.8f).weight(1f), verticalArrangement = Arrangement.spacedBy(fs * 0.15f)) {
                            Text(m.vodName(v.name), color = if (cur) Th.text else Th.text2, fontSize = fsp((if (rowH < fs * 4f) 0.95f else 1.15f) * k), fontWeight = if (cur) FontWeight.Bold else FontWeight.Normal,
                                maxLines = 1, overflow = if (cur && Th.motionFull) TextOverflow.Clip else TextOverflow.Ellipsis,
                                modifier = Modifier.fillMaxWidth().then(if (cur && Th.motionFull) Modifier.basicMarquee(iterations = Int.MAX_VALUE, initialDelayMillis = 700, delayMillis = 0, velocity = 45.dp) else Modifier))   // the chosen title scrolls to show all of its name
                            if (twoLines) Text(sym((if (v.rating.isNotEmpty()) "★ ${v.rating}   " else "") + v.year), color = Th.muted, fontSize = fsp(0.85f * k), maxLines = 1, overflow = if (cur && Th.motionFull) TextOverflow.Clip else TextOverflow.Ellipsis,
                                modifier = Modifier.fillMaxWidth().then(if (cur && Th.motionFull) Modifier.basicMarquee(iterations = Int.MAX_VALUE, initialDelayMillis = 700, delayMillis = 0, velocity = 45.dp) else Modifier))
                        }
                        if (v.id in favs) Text(sym("★"), color = Th.star, fontSize = fsp(1.2f), modifier = Modifier.padding(start = fs * 0.4f))
                    }
                    if (cur) Box(Modifier.matchParentSize().padding(fs * 0.15f).border(with(androidx.compose.ui.platform.LocalDensity.current) { 3.toDp() }, Th.accent, RoundedCornerShape(fs * Th.cr * 0.4f)))
                }
            }
        }
        VodContextMenu(m, d, favs, W, H, fs)
        DetailsFull(m, d, W, H, fs)
    }
}

/** A show's episodes: pictures down the left, the chosen one larger on the right. A show with several seasons opens on its seasons first. */
@Composable
fun EpisodesScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val show = m.episodesFor ?: return@WithFs
    val list = m.episodes
    val seasons = remember(list) { list.map { it.season }.distinct().sorted() }
    val several = seasons.size > 1
    // a show with a trailer opens on its list of seasons too (even with one), with Watch trailer as its last row
    val trailer = remember(list, m.uiRev) { if (list.isEmpty()) "" else m.trailerFor(show.name, show.year, Vod.trailers[show.id].orEmpty()) }
    val showSeasons = several || (seasons.size == 1 && trailer.isNotEmpty())
    var season by remember(list) { mutableStateOf<Int?>(null) }      // null: the list of seasons (when there are several)
    var cur by remember { mutableIntStateOf(0) }
    val fr = remember { FocusRequester() }
    LaunchedEffect(Unit) { fr.requestFocus() }
    // the episodes arrive: one season goes straight to them; several open on the list of seasons, on the one last watched
    LaunchedEffect(list) {
        if (list.isEmpty()) return@LaunchedEffect
        val last = list.firstOrNull { it.id == m.lastEpisodeOf(show.id) }
        if (!showSeasons) { season = seasons.first(); cur = list.indexOf(last).coerceAtLeast(0) }
        else { season = null; cur = if (last != null) seasons.indexOf(last.season).coerceAtLeast(0) else 0 }   // the seasons first, on the one watched last
    }
    val inSeasons = showSeasons && season == null
    val eps = remember(list, season, showSeasons) { if (!showSeasons) list else list.filter { it.season == season } }
    val rows = seasons.size + (if (trailer.isNotEmpty()) 1 else 0)        // the seasons, then Watch trailer
    val size = if (inSeasons) rows else eps.size
    val ls = rememberLazyListState()
    LaunchedEffect(cur, inSeasons) {
        val vis = ls.layoutInfo.visibleItemsInfo
        if (vis.isEmpty() || cur < vis.first().index) ls.scrollToItem(cur)
        else if (cur > vis.last().index - 1) ls.scrollToItem((cur - vis.size + 2).coerceAtLeast(0))
    }
    LaunchedEffect(m.resumeAsk == null) { if (m.resumeAsk == null) try { fr.requestFocus() } catch (_: Exception) {} }
    LaunchedEffect(show.id) { m.trailerError = "" }
    fun seasonDone(n: Int) = list.count { it.season == n && m.watched("vod:${it.id}") }
    BoxWithConstraints(
        Modifier.fillMaxSize().background(Th.bg).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
            if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent e.key == Key.DirectionCenter || e.key == Key.Enter
            when (e.key) {
                Key.DirectionUp -> { if (cur > 0) cur--; true }
                Key.DirectionDown -> { if (cur < size - 1) cur++; true }
                Key.PageUp -> { cur = (cur - 8).coerceAtLeast(0); true }
                Key.PageDown -> { cur = (cur + 8).coerceAtMost((size - 1).coerceAtLeast(0)); true }
                Key.DirectionCenter, Key.Enter, Key.NumPadEnter -> {
                    if (e.nativeKeyEvent.repeatCount == 0) {
                        if (inSeasons && cur >= seasons.size) m.openTrailer(trailer)
                        else if (inSeasons) { seasons.getOrNull(cur)?.let { n -> season = n
                            val last = list.firstOrNull { it.id == m.lastEpisodeOf(show.id) && it.season == n }
                            cur = list.filter { it.season == n }.indexOf(last).coerceAtLeast(0) } }
                        else eps.getOrNull(cur)?.let { m.playEpisodeAsk(show, it) }
                    }
                    true
                }
                Key.Back, Key.Escape, Key.DirectionLeft -> {
                    if (showSeasons && !inSeasons) { cur = seasons.indexOf(season).coerceAtLeast(0); season = null } else m.episodesFor = null
                    true
                }
                else -> false
            }
        }
    ) {
        val H = maxHeight
        val panelW = minOf(fs * 78f, maxWidth * 0.94f)
        val x0 = (maxWidth - panelW) / 2
        val topY = maxOf(fs, H * 0.05f)
        TitleWithRating(m.vodName(show.name) + if (showSeasons && !inSeasons) " - " + (if (season == 0) "Specials" else "Season $season") else "", show.rating, 1.9f,
            Modifier.offset(x0, topY).width(panelW))
        if (list.isEmpty()) Text(if (m.epsBusy) "Loading episodes…" else m.epsMsg.ifEmpty { "No episodes found" }, color = Th.muted, fontSize = fsp(1.2f),
            modifier = Modifier.offset(x0, topY + fs * 3f))
        if (inSeasons) {
            LazyColumn(Modifier.offset(x0, topY + fs * 3f).size(panelW * 0.56f, H - topY - fs * 4f), state = ls, verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
                itemsIndexed(seasons + (if (trailer.isNotEmpty()) listOf(-1) else emptyList())) { i, n ->
                    if (n == -1) {
                        val here = i == cur
                        Row(Modifier.fillMaxWidth().height(fs * 3.0f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.surface).padding(horizontal = fs * 1.2f),
                            verticalAlignment = Alignment.CenterVertically) {
                            Text(sym("\u25B8 Watch trailer"), color = if (here) Th.bg else Th.text, fontSize = fsp(1.2f), fontWeight = FontWeight.Bold, maxLines = 1)
                        }
                        if (m.trailerError.isNotBlank()) Text(m.trailerError, color = Th.warn, fontSize = fsp(0.85f), maxLines = 3, modifier = Modifier.padding(top = fs * 0.3f))
                        return@itemsIndexed
                    }
                    val here = i == cur
                    val count = list.count { it.season == n }; val done = seasonDone(n)
                    Row(Modifier.fillMaxWidth().height(fs * 3.6f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.surface).padding(horizontal = fs * 1.2f),
                        verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f)) {
                            Text(if (n == 0) "Specials" else "Season $n", color = if (here) Th.bg else Th.text, fontSize = fsp(1.25f), fontWeight = FontWeight.Bold, maxLines = 1)
                            Text("$count episode${if (count == 1) "" else "s"}" + if (done > 0) "   \u2022   $done watched" else "", color = if (here) Th.bg else Th.muted, fontSize = fsp(0.85f), maxLines = 1)
                        }
                        Text("\u203A", color = if (here) Th.bg else Th.faint, fontSize = fsp(1.6f))
                    }
                }
            }
            Column(Modifier.offset(x0 + panelW * 0.56f + fs * 1.5f, topY + fs * 3f).width(panelW * 0.44f - fs * 1.5f)) {
                val colW = panelW * 0.44f - fs * 1.5f
                val posterH = minOf(colW * 1.5f, H - topY - fs * 8f)          // never taller than the screen has room for
                Box(Modifier.width(posterH / 1.5f).height(posterH).clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(Th.field)) {
                    val img = show.icon.ifBlank { show.backdrop }
                    if (img.isNotBlank()) AsyncImage(img, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                }
                Spacer(Modifier.height(fs * 0.6f))
                Text("${seasons.size} season${if (seasons.size == 1) "" else "s"}   \u2022   ${list.size} episodes", color = Th.accent, fontSize = fsp(0.9f))
            }
            return@BoxWithConstraints
        }
        LazyColumn(Modifier.offset(x0, topY + fs * 3f).size(panelW * 0.56f, H - topY - fs * 4f), state = ls, verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
            itemsIndexed(eps) { i, e ->
                val here = i == cur
                Row(Modifier.fillMaxWidth().height(fs * 3.4f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.surface).padding(fs * 0.35f),
                    verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.fillMaxHeight().aspectRatio(16f / 9f).clip(RoundedCornerShape(fs * Th.cr * 0.3f)).background(if (here) Color(0x38FFFFFF) else Th.field), contentAlignment = Alignment.Center) {
                        Text("${e.num}", color = if (here) Th.bg else Th.faint, fontSize = fsp(1.2f), fontWeight = FontWeight.Bold)
                        if (e.icon.isNotBlank()) AsyncImage(e.icon, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                    }
                    val pg = m.progress("vod:${e.id}")
                    val seen = pg == null && m.watched("vod:${e.id}")
                    val t = m.episodeTitle(show, e)
                    Column(Modifier.weight(1f).fillMaxHeight().padding(start = fs * 0.7f, end = fs * 0.4f), verticalArrangement = Arrangement.Top) {
                        Text("Episode ${e.num}" + if (t.isNotEmpty()) " - $t" else "", color = if (here) Th.bg else Th.text, fontSize = fsp(1.05f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        if (pg != null) Text("Stopped at " + Recorder.clock(pg.first), color = if (here) Th.bg else Th.accent, fontSize = fsp(0.8f), maxLines = 1)
                    }
                    if (seen) Text(sym("\u2713"), color = if (here) Th.bg else Th.accent, fontSize = fsp(1.4f), fontWeight = FontWeight.Bold, modifier = Modifier.padding(end = fs * 0.4f))
                }
            }
        }
        val e = eps.getOrNull(cur)
        if (e != null) {
            val panelCol = panelW * 0.44f - fs * 1.5f
            Column(Modifier.offset(x0 + panelW * 0.56f + fs * 1.5f, topY + fs * 3f).width(panelCol)) {
                // the picture at the panel's full width, but never more than about half the room there is
                val maxPic = (H - topY - fs * 4f) * 0.5f
                Box(Modifier.width(minOf(panelCol, maxPic * 16f / 9f)).aspectRatio(16f / 9f).clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(Th.field)) {
                    val img = e.big.ifBlank { e.icon }
                    if (img.isNotBlank()) AsyncImage(img, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
                }
                Spacer(Modifier.height(fs * 0.7f))
                val t = m.episodeTitle(show, e)
                Text("Episode ${e.num}" + if (t.isNotEmpty()) " - $t" else "", color = Th.text, fontSize = fsp(1.2f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
                Spacer(Modifier.height(fs * 0.5f))
                InfoGrid(listOf("Runtime" to e.dur, "Aired" to e.air) + e.fileRows.ifEmpty { listOfNotNull(e.ext.takeIf { it.isNotBlank() }?.let { "Container" to it.uppercase() }) }, cols = 2, labelW = 6.2f, size = 0.8f)
                val plot = e.plot.ifBlank { show.plot }
                if (plot.isNotBlank()) {
                    Spacer(Modifier.height(fs * 1f))
                    Text(plot, color = Th.muted, fontSize = fsp(0.95f), maxLines = 8, overflow = TextOverflow.Ellipsis)
                }
            }
        }
    }
}


/** "Sort  [Provider's order] [Rating…]": Up from the top row, Left/Right to pick; it applies at once. */
@Composable
private fun SortBar(m: AppModel, modifier: Modifier, focused: Boolean) {
    val fs = LocalFs.current
    Row(modifier, horizontalArrangement = Arrangement.spacedBy(fs * 0.5f), verticalAlignment = Alignment.CenterVertically) {
        Text("Sort", color = Th.muted, fontSize = fsp(0.95f))
        m.vodSortLabels.forEachIndexed { i, label ->
            val on = i == m.vodSortIndex
            val bg = if (on && focused) Th.accent else if (on) Th.field else Color.Transparent
            Box(Modifier.height(fs * 1.9f).clip(RoundedCornerShape(50))
                .background(bg).border(if (on && focused) 0.dp else 1.dp, if (on) Th.accent else Th.muted, RoundedCornerShape(50))
                .padding(horizontal = fs * 0.7f), contentAlignment = Alignment.Center) {
                Text(label, color = if (on && focused) Th.bg else Th.text, fontSize = fsp(0.9f), fontWeight = if (on) FontWeight.Bold else FontWeight.Normal, maxLines = 1)
            }
        }
    }
}

/** The group's name with where you are in it ("14 of 212") beside it, in a quieter colour. */
@Composable
private fun TitleWithCount(m: AppModel, size: Float, modifier: Modifier) {
    val fs = LocalFs.current
    Row(modifier, verticalAlignment = Alignment.Bottom) {
        Text(m.vodTitle, color = Th.text, fontSize = fsp(size), fontWeight = FontWeight.Bold, maxLines = 1,
            overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
        if (m.vodItems.isNotEmpty()) Text("${m.vodIdx + 1} of ${m.vodItems.size}", color = Th.muted, fontSize = fsp(size * 0.85f), maxLines = 1,
            modifier = Modifier.padding(start = fs * 0.9f, bottom = fs * size * 0.12f))
    }
}

/** A slim scroll bar. It brightens for a moment when you move, and rests dimmer, so it hints there is more without saying so. */
@Composable
private fun VodBar(total: Float, first: Float, visible: Float, h: Dp, wake: Any?, modifier: Modifier) {
    if (visible >= total - 0.01f) return
    val fs = LocalFs.current
    var awake by remember { mutableStateOf(false) }
    LaunchedEffect(wake) { awake = true; delay(2500); awake = false }
    val a by androidx.compose.animation.core.animateFloatAsState(if (awake) 1f else 0.45f, androidx.compose.animation.core.tween(if (Th.motionOn) 300 else 0), label = "vbar")
    val thumb = maxOf(fs * 2f, h * (visible / total))
    val pos = if (total - visible > 0f) (first / (total - visible)).coerceIn(0f, 1f) else 0f
    Box(modifier.width(fs * 0.25f).height(h).alpha(a).clip(androidx.compose.foundation.shape.RoundedCornerShape(fs)).background(Th.line)) {
        Box(Modifier.offset(y = (h - thumb) * pos).fillMaxWidth().height(thumb).clip(androidx.compose.foundation.shape.RoundedCornerShape(fs)).background(Th.accent))
    }
}

/** The whole description on one screen: Up/Down scroll it, any other key closes it. */
@Composable
private fun DetailsFull(m: AppModel, d: VodItem?, W: Dp, H: Dp, fs: Dp) {
    if (!m.detailsOpen || d == null) return
    val ss = rememberScrollState()
    LaunchedEffect(m.detailsDy) { ss.scrollTo(m.detailsDy.coerceIn(0, ss.maxValue)) }
    Box(Modifier.fillMaxSize().background(Th.bg)) {
        Column(Modifier.offset(fs * 3f, fs * 2f).width(minOf(W - fs * 6f, fs * 60f)).height(H - fs * 4f).verticalScroll(ss), verticalArrangement = Arrangement.spacedBy(fs * 0.9f)) {
            Text(m.vodName(d.name), color = Th.text, fontSize = fsp(2.2f), fontWeight = FontWeight.Bold)
            Text(sym((if (d.rating.isNotEmpty()) "★ ${d.rating}   •   " else "") + listOf(d.year, d.duration, d.genre).filter { it.isNotBlank() }.joinToString("   •   ")), color = Th.text2, fontSize = fsp(1.2f))
            if (d.cast.isNotBlank()) Text("Cast:   ${d.cast}", color = Th.text2, fontSize = fsp(1.2f))
            if (d.director.isNotBlank()) Text("Director:   ${d.director}", color = Th.text2, fontSize = fsp(1.2f))
            if (d.plot.isNotBlank()) Text(d.plot, color = Th.text, fontSize = fsp(1.3f), lineHeight = fsp(1.3f) * 1.15f)
        }
    }
}

/** The menu button on a title, like a right click: favourite or not, and the whole description. */
@Composable
private fun VodContextMenu(m: AppModel, d: VodItem?, favs: Set<String>, W: Dp, H: Dp, fs: Dp) {
    if (!m.ctxOpen || d == null) return
    val rows = listOf(if (d.id in favs) "Remove from favourites" else "Add to favourites", "Full description")
    Box(Modifier.fillMaxSize().background(Color(0xAA000000)), contentAlignment = Alignment.Center) {
        Column(Modifier.width(minOf(W * 0.8f, fs * 30f)).clip(RoundedCornerShape(fs * Th.cr * 0.8f)).background(Th.bg)
            .border(2.dp, Th.accent, RoundedCornerShape(fs * Th.cr * 0.8f)).padding(fs), verticalArrangement = Arrangement.spacedBy(fs * 0.25f)) {
            Text(m.vodName(d.name), color = Th.text, fontSize = fsp(1.2f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(bottom = fs * 0.4f))
            rows.forEachIndexed { i, label ->
                val on = i == m.ctxIdx
                Box(Modifier.fillMaxWidth().height(fs * 2.4f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (on) Th.accent else Th.field), contentAlignment = Alignment.CenterStart) {
                    Text(label, color = if (on) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = if (on) FontWeight.Bold else FontWeight.Normal, modifier = Modifier.padding(horizontal = fs * 0.8f))
                }
            }
        }
    }
}
