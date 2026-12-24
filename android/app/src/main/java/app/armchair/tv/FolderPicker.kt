package app.armchair.tv

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.io.File
import kotlinx.coroutines.launch

/** One line of the folder browser: what it shows, and where it leads (null: the line that picks the folder being shown). */
private class FRow(val label: String, val to: File?, val kind: Int)      // 0 pick this folder, 1 up, 2 a folder

private const val ROOT = "/storage"

/** The folder one level up, treating the device's storage places as the top (so "Internal storage" and each USB drive / SD card sit side by side). */
private fun upOf(d: File): File? = when {
    d.path == ROOT -> null
    d.parentFile?.path == ROOT || d.parentFile?.path == "$ROOT/emulated" -> File(ROOT)
    else -> d.parentFile
}

private fun rowsOf(d: File): List<FRow> {
    val out = ArrayList<FRow>()
    if (d.path != ROOT) out += FRow(d.path, d, 0)
    upOf(d)?.let { out += FRow(if (it.path == ROOT) "Storage places" else it.name.ifEmpty { it.path }, it, 1) }
    val kids: List<Pair<String, File>> = try {
        if (d.path == ROOT) (d.listFiles()?.toList().orEmpty().mapNotNull { f ->
            when (f.name) { "emulated" -> "Internal storage" to File("$ROOT/emulated/0"); "self" -> null; else -> (f.name + "  (USB drive / SD card)") to f }
        })
        else d.listFiles { f -> f.isDirectory && !f.name.startsWith(".") }?.sortedBy { it.name.lowercase() }?.map { it.name to it }.orEmpty()
    } catch (_: Exception) { emptyList() }
    for ((label, f) in kids) out += FRow(label, f, 2)
    return out
}

/**
 * A folder browser for choosing where recordings are saved: Up / Down move, OK opens a folder (or picks the one shown, on the first line),
 * Left goes up a level, Back closes it. Plain file access, since not every box has the system's own file chooser.
 */
@Composable
fun FolderPickerScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    var dir by remember { mutableStateOf(Recorder.custom(m) ?: File(android.os.Environment.getExternalStorageDirectory().path)) }
    var cur by remember { mutableIntStateOf(0) }
    var note by remember { mutableStateOf("") }
    val scope = rememberCoroutineScope()
    // read off the main thread: a big folder, or a slow disk, must not stop the remote working
    val rows by produceState(emptyList<FRow>(), dir) { value = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { rowsOf(dir) } }
    val fr = remember { FocusRequester() }
    val ls = rememberLazyListState()
    LaunchedEffect(Unit) { fr.requestFocus() }
    LaunchedEffect(dir) { cur = 0; ls.scrollToItem(0) }
    LaunchedEffect(cur) {
        val vis = ls.layoutInfo.visibleItemsInfo
        if (vis.isEmpty()) return@LaunchedEffect
        if (cur <= vis.first().index) ls.scrollToItem(cur) else if (cur >= vis.last().index) ls.scrollToItem((cur - (vis.size - 2)).coerceAtLeast(0))
    }
    BackHandler { m.folderPick = false }
    fun choose() {
        val r = rows.getOrNull(cur) ?: return
        when (r.kind) {
            0 -> {
                // proved by writing a file, not guessed from the permissions
                val d = dir; note = "Checking…"
                scope.launch {
                    val ok = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { try { val t = File(d, ".armchair_test"); t.writeText("x"); t.delete(); true } catch (_: Exception) { false } }
                    if (ok) { m.setUi("recpath", d.path); m.pickNote = ""; m.refreshRecs(); m.folderPick = false }
                    else note = "Recordings can't be saved in this folder. Pick another."
                }
            }
            else -> { note = ""; dir = r.to ?: return }
        }
    }
    Box(Modifier.fillMaxSize().background(Th.bg).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
        val ok = e.key == Key.DirectionCenter || e.key == Key.Enter || e.key == Key.NumPadEnter
        if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent ok
        when {
            e.key == Key.DirectionUp -> { cur = (cur - 1).coerceAtLeast(0); true }
            e.key == Key.DirectionDown -> { cur = (cur + 1).coerceAtMost((rows.size - 1).coerceAtLeast(0)); true }
            e.key == Key.PageUp -> { cur = (cur - 8).coerceAtLeast(0); true }
            e.key == Key.PageDown -> { cur = (cur + 8).coerceAtMost((rows.size - 1).coerceAtLeast(0)); true }
            e.key == Key.DirectionLeft -> { upOf(dir)?.let { note = ""; dir = it }; true }
            ok -> { if (e.nativeKeyEvent.repeatCount == 0) choose(); true }
            else -> false
        }
    }) {
        Column(Modifier.align(Alignment.TopCenter).padding(top = fs * 2f, bottom = fs).width(minOf(fs * 40f, androidx.compose.ui.platform.LocalConfiguration.current.screenWidthDp.dp * 0.88f)),
            verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
            Text("Choose a folder for recordings", color = Th.text, fontSize = fsp(1.7f), fontWeight = FontWeight.Bold, maxLines = 1)
            Text("Up / Down choose, OK opens a folder. OK on the top line picks the folder shown. Left goes up, Back cancels.", color = Th.muted, fontSize = fsp(0.85f))
            if (note.isNotEmpty()) Text(note, color = Th.warn, fontSize = fsp(0.95f))
            Spacer(Modifier.height(fs * 0.2f))
            LazyColumn(Modifier.fillMaxWidth().weight(1f), state = ls, verticalArrangement = Arrangement.spacedBy(fs * 0.25f)) {
                itemsIndexed(rows) { i, r ->
                    val here = i == cur
                    val pick = r.kind == 0
                    Box(Modifier.fillMaxWidth().height(fs * 2.9f).clip(RoundedCornerShape(fs * Th.cr * 0.4f))
                        .background(if (here) Th.accent else if (pick) Th.surface else Th.field)
                        .clickable { cur = i; choose() }.padding(horizontal = fs * 0.9f), contentAlignment = Alignment.CenterStart) {
                        Text((if (pick) "Use this folder:  " else if (r.kind == 1) "‹  " else "›  ") + r.label,
                            color = if (here) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = if (pick || here) FontWeight.Bold else FontWeight.Normal,
                            maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
        }
    }
}
