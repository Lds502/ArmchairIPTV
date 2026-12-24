package app.armchair.tv

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.*
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

/** The guide's channel menu: which favourite lists this channel is in. */
@Composable
fun ChannelMenu(m: AppModel, c: Channel, idx: Int) {
    val fs = LocalFs.current
    Box(Modifier.fillMaxSize().background(Color(0xAA000000)), contentAlignment = Alignment.Center) {
        Column(Modifier.width(fs * 30f).clip(RoundedCornerShape(fs * Th.cr * 0.8f)).background(Th.surface).border(1.dp, Th.line, RoundedCornerShape(fs * Th.cr * 0.8f)).padding(fs * 1.2f),
            verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
            Text(c.name, color = Th.text, fontSize = fsp(1.4f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text("Favourite lists. OK ticks or unticks, Back closes.", color = Th.muted, fontSize = fsp(0.85f))
            Spacer(Modifier.height(fs * 0.3f))
            for (i in 0..m.favLists.size + 1) {
                if (i == m.favLists.size + 1) {
                    val here = i == idx; val on = c.id in m.recording; val fg = if (here) Th.bg else Th.text
                    Box(Modifier.fillMaxWidth().height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (here) Th.accent else Th.field), contentAlignment = Alignment.CenterStart) {
                        Text(sym(if (on) "■  Stop recording" else "●  Record this channel"), color = fg, fontSize = fsp(1.1f), modifier = Modifier.padding(start = fs))
                    }
                    continue
                }
                val here = i == idx
                Box(Modifier.fillMaxWidth().height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (here) Th.accent else Th.field), contentAlignment = Alignment.CenterStart) {
                    val fg = if (here) Th.bg else Th.text
                    if (i < m.favLists.size) {
                        Text(sym((if (m.inList(i, c.key)) "☑  " else "☐  ") + m.favLists[i].name), color = fg, fontSize = fsp(1.1f), maxLines = 1, modifier = Modifier.padding(start = fs))
                    } else Text("+  New list", color = fg, fontSize = fsp(1.1f), modifier = Modifier.padding(start = fs))
                }
            }
        }
    }
}

/** Manage favourites: lists on the left, the chosen list's channels on the right. */
@Composable
fun FavouritesScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    var col by remember { mutableIntStateOf(0) }
    var li by remember { mutableIntStateOf(0) }
    var ci by remember { mutableIntStateOf(0) }
    var grab by remember { mutableStateOf(false) }
    var overlay by remember { mutableStateOf("") }      // "", list, chan, move, rename, delete
    var ov by remember { mutableIntStateOf(0) }
    var text by remember { mutableStateOf("") }
    var note by remember { mutableStateOf("") }
    val fr = remember { FocusRequester() }
    val tf = remember { FocusRequester() }
    LaunchedEffect(overlay) { if (overlay == "rename") tf.requestFocus() else fr.requestFocus() }

    val lists = m.favLists
    if (li > lists.size - 1) li = lists.size - 1
    val items = m.favChannels(li)
    if (ci > items.size - 1) ci = (items.size - 1).coerceAtLeast(0)
    val by = remember(m.channels) { m.channels.associateBy { it.key } }
    val keys = lists.getOrNull(li)?.keys.orEmpty().filter { it in by }
    val ls = rememberLazyListState()
    LaunchedEffect(ci, col) {
        val vis = ls.layoutInfo.visibleItemsInfo
        if (vis.isEmpty() || ci < vis.first().index) ls.scrollToItem(ci) else if (ci > vis.last().index - 1) ls.scrollToItem((ci - vis.size + 2).coerceAtLeast(0))
    }
    val listOpts = if (li == 0) listOf("Close") else listOf("Rename", "Delete list", "Close")
    val chanOpts = listOf("Remove from this list", "Move to another list…", "Close")

    BoxWithConstraints(
        Modifier.fillMaxSize().background(Th.bg).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
            val ok = e.key == Key.DirectionCenter || e.key == Key.Enter || e.key == Key.NumPadEnter
            if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent ok && overlay != "rename"
            val back = e.key == Key.Back || e.key == Key.Escape
            if (overlay == "rename") {
                when {
                    ok -> { m.renameList(li, text); overlay = "" }
                    back -> overlay = ""
                    else -> return@onPreviewKeyEvent false
                }
                return@onPreviewKeyEvent true
            }
            if (overlay != "") {
                val opts = when (overlay) { "list" -> listOpts; "chan" -> chanOpts; "move" -> lists.indices.filter { it != li }.map { lists[it].name }; else -> listOf("Keep it", "Delete") }
                when {
                    e.key == Key.DirectionUp -> ov = (ov - 1 + opts.size) % opts.size
                    e.key == Key.DirectionDown -> ov = (ov + 1) % opts.size
                    e.key == Key.DirectionLeft && overlay == "delete" -> ov = 0
                    e.key == Key.DirectionRight && overlay == "delete" -> ov = 1
                    back || e.key == Key.Menu -> overlay = ""
                    ok && e.nativeKeyEvent.repeatCount == 0 -> {
                        val o = opts.getOrNull(ov).orEmpty()
                        when (overlay) {
                            "list" -> when (o) {
                                "Rename" -> { text = lists[li].name; overlay = "rename" }
                                "Delete list" -> { overlay = "delete"; ov = 0 }
                                else -> overlay = ""
                            }
                            "delete" -> { if (ov == 1) { m.deleteList(li); li = 0; col = 0 }; overlay = "" }
                            "chan" -> when (o) {
                                "Remove from this list" -> { keys.getOrNull(ci)?.let { m.removeFromList(li, setOf(it)); note = "Channel removed" }; overlay = "" }
                                "Move to another list…" -> { if (lists.size > 1) { overlay = "move"; ov = 0 } else { note = "There is no other list to move to"; overlay = "" } }
                                else -> overlay = ""
                            }
                            "move" -> {
                                val target = lists.indices.filter { it != li }.getOrNull(ov)
                                if (target != null) keys.getOrNull(ci)?.let { m.moveToList(li, target, it); note = "Moved to ${lists[target].name}" }
                                overlay = ""
                            }
                        }
                    }
                }
                return@onPreviewKeyEvent true
            }
            note = ""
            if (col == 0) when {
                e.key == Key.DirectionUp -> { if (li > 0) { li--; ci = 0 } }
                e.key == Key.DirectionDown -> { if (li < lists.size) { li++; ci = 0 } }
                (e.key == Key.DirectionRight || ok) && e.nativeKeyEvent.repeatCount == 0 -> {
                    if (li >= lists.size) { li = m.newList(); ci = 0 } else if (keys.isNotEmpty()) col = 1
                }
                e.key == Key.Menu -> if (li < lists.size) { overlay = "list"; ov = 0 }
                back -> m.favScreenOpen = false
                else -> return@onPreviewKeyEvent false
            } else when {
                e.key == Key.DirectionUp -> { if (grab && ci > 0) { m.reorder(li, ci, ci - 1) }; if (ci > 0) ci-- }
                e.key == Key.DirectionDown -> { if (grab && ci < keys.size - 1) { m.reorder(li, ci, ci + 1) }; if (ci < keys.size - 1) ci++ }
                ok && e.nativeKeyEvent.repeatCount == 0 -> grab = !grab
                e.key == Key.Menu -> { overlay = "chan"; ov = 0; grab = false }
                e.key == Key.DirectionLeft || back -> { if (grab) grab = false else col = 0 }
                else -> return@onPreviewKeyEvent false
            }
            true
        }
    ) {
        val H = maxHeight
        val W = maxWidth
        val x0 = (W - fs * 50f) / 2
        Text("Favourites", color = Th.text, fontSize = fsp(1.9f), fontWeight = FontWeight.Bold, modifier = Modifier.offset(x0, fs * 1.2f))
        Text("OK opens a list or picks up a channel to move it. Menu: more options. Left goes back.", color = Th.muted, fontSize = fsp(0.85f), modifier = Modifier.offset(x0, fs * 3.7f))
        Column(Modifier.offset(x0, fs * 5.5f).width(fs * 16f), verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
            for (i in 0..lists.size) {
                val here = i == li
                val strong = here && col == 0
                Box(Modifier.fillMaxWidth().height(fs * 2.8f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (strong) Th.accent else if (here) Th.surface else Color.Transparent), contentAlignment = Alignment.CenterStart) {
                    Text(sym(if (i < lists.size) "★ ${lists[i].name}  (${lists[i].keys.size})" else "+  New list"), color = if (strong) Th.bg else Th.text, fontSize = fsp(1.05f),
                        maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(horizontal = fs * 0.8f))
                }
            }
        }
        Box(Modifier.offset(x0 + fs * 17f, fs * 5.5f).size(fs * 33f, H - fs * 7f)) {
            if (keys.isEmpty()) Text(if (li < lists.size) "No channels in this list yet. Press Menu on a channel in the guide to add it." else "", color = Th.muted, fontSize = fsp(1f))
            LazyColumn(Modifier.fillMaxSize(), state = ls, verticalArrangement = Arrangement.spacedBy(fs * 0.25f)) {
                itemsIndexed(keys, key = { _, k -> k }) { i, k ->
                    val c = by[k]
                    val here = col == 1 && i == ci
                    Box(Modifier.fillMaxWidth().height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (here && grab) Th.warn else if (here) Th.accent else Th.surface), contentAlignment = Alignment.CenterStart) {
                        Text(sym((if (here && grab) "⇅  " else "") + (c?.name ?: k)), color = if (here) Th.bg else Th.text, fontSize = fsp(1.05f), maxLines = 1,
                            overflow = TextOverflow.Ellipsis, modifier = Modifier.padding(horizontal = fs * 0.9f))
                    }
                }
            }
        }
        if (note.isNotEmpty()) Text(note, color = Th.accent, fontSize = fsp(0.95f), modifier = Modifier.offset(x0, H - fs * 1.6f))

        if (overlay != "") Box(Modifier.fillMaxSize().background(Color(0xCC000000)), contentAlignment = Alignment.Center) {
            Column(Modifier.width(fs * 28f).clip(RoundedCornerShape(fs * Th.cr * 0.8f)).background(Th.surface).border(1.dp, Th.line, RoundedCornerShape(fs * Th.cr * 0.8f)).padding(fs * 1.2f),
                verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
                if (overlay == "rename") {
                    Text("Rename list", color = Th.text, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold)
                    Box(Modifier.fillMaxWidth().height(fs * 2.5f).clip(RoundedCornerShape(fs * Th.cr * 0.3f)).background(Th.field).border(3.dp, Th.accent, RoundedCornerShape(fs * Th.cr * 0.3f)).padding(horizontal = fs * 0.6f), contentAlignment = Alignment.CenterStart) {
                        BasicTextField(text, { text = it }, singleLine = true, modifier = Modifier.fillMaxWidth().focusRequester(tf),
                            textStyle = TextStyle(color = Th.text, fontSize = fsp(1.1f)), cursorBrush = SolidColor(Th.accent))
                    }
                    Text("OK saves, Back cancels", color = Th.faint, fontSize = fsp(0.8f))
                } else if (overlay == "delete") {
                    Text("Delete “${lists.getOrNull(li)?.name.orEmpty()}”?", color = Th.text, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold, maxLines = 1)
                    Row(horizontalArrangement = Arrangement.spacedBy(fs)) {
                        listOf("Keep it", "Delete").forEachIndexed { k, l ->
                            Box(Modifier.width(fs * 8f).height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (ov == k) (if (k == 1) Th.warn else Th.accent) else Th.field), contentAlignment = Alignment.Center) {
                                Text(l, color = if (ov == k) Th.bg else Th.text, fontSize = fsp(1.05f), fontWeight = FontWeight.Bold)
                            }
                        }
                    }
                } else {
                    val opts = when (overlay) { "list" -> listOpts; "chan" -> chanOpts; else -> lists.indices.filter { it != li }.map { lists[it].name } }
                    Text(if (overlay == "move") "Move to" else "Options", color = Th.text, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold)
                    opts.forEachIndexed { k, o ->
                        Box(Modifier.fillMaxWidth().height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (ov == k) Th.accent else Th.field), contentAlignment = Alignment.CenterStart) {
                            Text(o, color = if (ov == k) Th.bg else Th.text, fontSize = fsp(1.05f), modifier = Modifier.padding(start = fs))
                        }
                    }
                }
            }
        }
    }
}
