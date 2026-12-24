package app.armchair.tv

import android.util.Log
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.foundation.focusable
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.*
import okhttp3.Request
import java.io.File
import java.text.SimpleDateFormat
import java.util.*

val RECLIMIT_OPTS = listOf("off" to "Until I stop it", "30" to "30 minutes", "60" to "1 hour", "120" to "2 hours", "180" to "3 hours", "240" to "4 hours")

/** A recording's file. It ends the recording with [IOException] while the storage still has a little room: a full one stops other apps, and the box, from working.
 *  What was written stays. */
class RoomStream(private val free: () -> Long, open: () -> java.io.OutputStream) : java.io.OutputStream() {
    private var sinceLook = 0L
    init { if (low(START)) throw java.io.IOException("not enough free space, it needs ${START shr 20} MB") }
    private val out = open()
    // (0 is what a storage that does not say answers)
    private fun low(needed: Long) = free() in 1 until needed
    override fun write(b: Int) = write(byteArrayOf(b.toByte()))
    override fun write(b: ByteArray, off: Int, len: Int) {
        sinceLook += len
        if (sinceLook >= EVERY) { sinceLook = 0L; if (low(LEFT)) throw java.io.IOException("the storage is full. What was recorded is saved") }
        out.write(b, off, len)
    }
    override fun flush() = out.flush()
    override fun close() = out.close()
    companion object {
        private const val MB = 1024L * 1024
        const val START = 200 * MB
        const val LEFT = 100 * MB
        const val EVERY = 16 * MB
    }
}

/** Records a live stream straight to a file in the app's storage (Android/data/app.armchair.tv/files/Recordings). */
object Recorder {
    /** Where new recordings go: the storage chosen in Settings, or the first one if that is gone. */
    /** The folder picked with the browser (Settings > Recording), if it can still be written to. */
    fun custom(m: AppModel): File? {
        val p = m.ui("recpath", "")
        if (p.isEmpty()) return null
        return try { File(p).also { it.mkdirs() }.takeIf { it.isDirectory && it.canWrite() } } catch (_: Exception) { null }
    }
    fun dir(m: AppModel): File { custom(m)?.let { return it }; val all = m.recDirs(); return all.getOrElse(m.uiInt("recdir", 0)) { all[0] }.also { it.mkdirs() } }

    /** A new file in [dir]: a second recording of a channel in the same minute gets a number, not the first one's place. */
    fun newFile(dir: File, name: String): File = generateSequence(1) { it + 1 }.map { File(dir, if (it == 1) "$name.ts" else "${name}_$it.ts") }.first { !it.exists() }

    /** Recordings on every storage, newest first. */
    fun list(m: AppModel): List<File> = (m.recDirs() + listOfNotNull(custom(m))).distinct().flatMap { d -> d.listFiles { f -> f.isFile && f.length() > 0 && f.extension.equals("ts", true) }?.toList() ?: emptyList() }.sortedByDescending { it.lastModified() }

    fun title(f: File): String {
        val n = f.nameWithoutExtension
        val i = n.lastIndexOf("__")
        return if (i > 0) n.substring(0, i).replace('_', ' ') else n
    }
    fun whenOf(f: File): String {
        val t = java.util.Calendar.getInstance().apply { timeInMillis = f.lastModified() }
        val now = java.util.Calendar.getInstance()
        val clock = SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date(f.lastModified()))
        fun same(a: java.util.Calendar, b: java.util.Calendar) = a.get(java.util.Calendar.YEAR) == b.get(java.util.Calendar.YEAR) && a.get(java.util.Calendar.DAY_OF_YEAR) == b.get(java.util.Calendar.DAY_OF_YEAR)
        if (same(t, now)) return "today $clock"
        now.add(java.util.Calendar.DAY_OF_YEAR, -1)
        if (same(t, now)) return "yesterday $clock"
        return SimpleDateFormat("EEE dd MMM ", Locale.getDefault()).format(Date(f.lastModified())) + clock
    }
    fun clock(ms: Long): String { val s = ms / 1000; return if (s >= 3600) "%d:%02d:%02d".format(s / 3600, s / 60 % 60, s % 60) else "%d:%02d".format(s / 60, s % 60) }
    fun size(b: Long): String = when {
        b >= 1L shl 30 -> "%.1f GB".format(b / 1073741824.0)
        b >= 1L shl 20 -> "%.1f MB".format(b / 1048576.0)
        b >= 1L shl 10 -> "%.0f KB".format(b / 1024.0)
        else -> "$b B"
    }

    private fun file(out: File) = java.io.BufferedOutputStream(RoomStream({ out.parentFile!!.usableSpace }) { java.io.FileOutputStream(out) }, 256 * 1024)

    /** Records from the rewind copy the player is playing from: from the part on screen now, on to each new one. */
    suspend fun fromShift(pb: Playback, ts: TimeShift, out: File, limitMin: Int, onBytes: (Long) -> Unit) {
        val wall = pb.wall()
        val end = if (limitMin > 0) System.currentTimeMillis() + limitMin * 60_000L else Long.MAX_VALUE
        kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
            file(out).use { o ->
                ts.copyFrom(wall, o, onBytes) { !isActive || System.currentTimeMillis() >= end }
            }
        }
    }

    /** Copies what the full-screen player downloads into [out] until cancelled, [limitMin] minutes pass, or the player moves to something else.
     *  Called on the main thread, where a player may be asked; the file is written on another. */
    suspend fun tee(pb: Playback, out: File, limitMin: Int, onBytes: (Long) -> Unit) = coroutineScope {
        val p = pb.player
        val uri0 = p.currentMediaItem?.localConfiguration?.uri
        val end = if (limitMin > 0) System.currentTimeMillis() + limitMin * 60_000L else Long.MAX_VALUE
        // The player has downloaded ahead of the picture: begin with the part of that already downloaded which is still to be shown.
        val vf = p.videoFormat
        val rate = (if ((vf?.averageBitrate ?: -1) > 0) vf!!.averageBitrate else if ((vf?.bitrate ?: -1) > 0) vf!!.bitrate else 6_000_000) + 192_000
        val lead = (p.totalBufferedDuration / 1000.0 * rate / 8).toLong()
        val extra = 6L * rate / 8       // a few seconds before it too, to find the key frame the picture is on
        val q = ByteQueue()
        val bytes = java.util.concurrent.atomic.AtomicLong()
        val writer = launch(Dispatchers.IO) {
            file(out).use { o -> writeTap(pb.tap, q, lead, extra, o) { bytes.set(it) } }
        }
        try {
            while (writer.isActive && System.currentTimeMillis() < end) {
                delay(500); onBytes(bytes.get())
                if (p.currentMediaItem?.localConfiguration?.uri != uri0) break      // the player went to another channel
            }
        } finally { q.close() }      // what is still waiting is written before this returns
    }

    /** Copies the stream into [out] until cancelled or [limitMin] minutes pass. */
    suspend fun run(m: AppModel, c: Channel, out: File, limitMin: Int, onBytes: (Long) -> Unit) = withContext(Dispatchers.IO) {
        var url = c.url
        if (url.startsWith("stalker:")) {
            val l = m.currentLogin
            url = Stalker.link(l?.server.orEmpty(), l?.user.orEmpty(), url.removePrefix("stalker:")) ?: error("no link")
        } else if (m.ui("stream", "m3u8") == "ts") url = Regex("(/live/[^/]+/[^/]+/[^/.]+)\\.m3u8$").replace(url, "$1.ts")
        // HLS lists cannot be copied byte for byte; ask for the transport stream instead
        if (url.contains(".m3u8")) url = url.replace(".m3u8", ".ts")
        val (clean, basic) = splitAuth(url)
        val req = Request.Builder().url(clean).header("User-Agent", Http.userAgent).apply { basic?.let { header("Authorization", it) } }.build()
        val end = if (limitMin > 0) System.currentTimeMillis() + limitMin * 60_000L else Long.MAX_VALUE
        Http.client.newBuilder().readTimeout(30, java.util.concurrent.TimeUnit.SECONDS).build().newCall(req).execute().use { r ->
            if (!r.isSuccessful) error("HTTP ${r.code}")
            val src = r.body?.byteStream() ?: error("empty")
            file(out).use { o ->
                val buf = ByteArray(64 * 1024); var total = 0L
                while (isActive && System.currentTimeMillis() < end) {
                    val n = src.read(buf); if (n < 0) break
                    o.write(buf, 0, n); total += n; onBytes(total)
                }
            }
        }
    }
}

/** The My recordings page: full screen with no side menu, like Settings. Back returns to the menu. */
@Composable
fun RecordingsScreen(m: AppModel) = WithFs {
    val fr = remember { androidx.compose.ui.focus.FocusRequester() }
    LaunchedEffect(Unit) { m.refreshRecs(); m.recMenu = null; fr.requestFocus() }
    Box(Modifier.fillMaxSize().background(Th.bg).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
        val k = e.key
        val isOk = k == Key.DirectionCenter || k == Key.Enter || k == Key.NumPadEnter
        if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent isOk
        val rep = e.nativeKeyEvent.repeatCount
        val ok = isOk
        val back = k == Key.Back || k == Key.Escape
        val menu = m.recMenu
        val cur = m.recFiles.getOrNull(m.recIdx)
        if (menu != null) {
            when {
                k == Key.DirectionUp -> m.recMenuIdx = (m.recMenuIdx - 1).coerceAtLeast(0)
                k == Key.DirectionDown -> m.recMenuIdx = (m.recMenuIdx + 1).coerceAtMost(menu.size - 1)
                ok && rep == 0 -> if (cur != null) m.recAction(menu[m.recMenuIdx].first, cur)
                back || k == Key.DirectionLeft -> m.recMenu = null
            }
            return@onPreviewKeyEvent true
        }
        val last = (m.recFiles.size - 1).coerceAtLeast(0)
        when {
            k == Key.DirectionUp -> m.recIdx = (m.recIdx - 1).coerceAtLeast(0)
            k == Key.DirectionDown -> m.recIdx = (m.recIdx + 1).coerceAtMost(last)
            k == Key.PageUp -> m.recIdx = (m.recIdx - 8).coerceAtLeast(0)
            k == Key.PageDown -> m.recIdx = (m.recIdx + 8).coerceAtMost(last)
            k == Key.MoveHome -> m.recIdx = 0
            k == Key.MoveEnd -> m.recIdx = last
            ok && rep == 0 -> cur?.let { m.playRec(it) }
            k == Key.DirectionRight || k == Key.Menu || k == Key.Delete || k == Key.F -> cur?.let { m.recMenu = m.recOptions(it); m.recMenuIdx = 0 }
            back -> m.recOpen = false
            k == Key.DirectionLeft -> {}
            else -> return@onPreviewKeyEvent false
        }
        true
    }) { RecordingsContent(m, true) }
}

@Composable
fun RecordingsContent(m: AppModel, focused: Boolean) {
    val fs = LocalFs.current
    val files = m.recFiles
    val ls = rememberLazyListState()
    LaunchedEffect(m.recIdx) { if (files.isNotEmpty()) ls.animateScrollToItem((m.recIdx - 3).coerceAtLeast(0)) }
    Box(Modifier.fillMaxSize()) {
    Column(Modifier.fillMaxSize().padding(start = fs * 3f, top = fs * 2f, end = fs * 3f, bottom = fs * 1.2f)) {
        Text("My recordings", color = Th.text, fontSize = fsp(1.9f), fontWeight = FontWeight.Bold)
        Spacer(Modifier.height(fs * 0.3f))
        val folder = remember(m.recFiles) { try { Recorder.dir(m).absolutePath.removePrefix("/storage/emulated/0/") } catch (_: Exception) { "" } }
        Text("Folder: $folder" + if (m.recording.isEmpty()) "" else "     Recording: " + m.recording.values.joinToString { it.name } + "  (" + Recorder.size(m.recBytes) + ")",
            color = Th.muted, fontSize = fsp(0.95f), maxLines = 1, overflow = TextOverflow.Ellipsis)
        Spacer(Modifier.height(fs * 1.2f))
        if (files.isEmpty()) Text("Nothing recorded yet", color = Th.muted, fontSize = fsp(1.2f), modifier = Modifier.padding(top = fs * 2f))
        LazyColumn(state = ls, verticalArrangement = Arrangement.spacedBy(fs * 0.35f)) {
            itemsIndexed(files, key = { _, f -> f.name }) { i, f ->
                val here = focused && i == m.recIdx
                val live = m.recording.values.any { it.file == f }
                Row(Modifier.fillMaxWidth().height(fs * 3.6f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.cell).padding(horizontal = fs * 1.1f),
                    verticalAlignment = Alignment.CenterVertically) {
                    val fg = if (here) Th.bg else Th.text
                    val pg = m.progress("rec:" + f.name)
                    Column(Modifier.weight(1f)) {
                        Text(Recorder.title(f), color = fg, fontSize = fsp(1.25f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        Text(Recorder.whenOf(f) + "  ·  " + Recorder.size(f.length()) + (if (live) "  ·  recording now" else if (pg != null) "  ·  stopped at " + Recorder.clock(pg.first) else ""),
                            color = if (here) fg else Th.muted, fontSize = fsp(0.9f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                        if (pg != null && pg.second > 0) Box(Modifier.padding(top = fs * 0.2f).fillMaxWidth(0.5f).height(4.dp).clip(RoundedCornerShape(2.dp)).background(if (here) Th.bg.copy(alpha = 0.3f) else Th.line)) {
                            Box(Modifier.fillMaxWidth((pg.first.toFloat() / pg.second).coerceIn(0f, 1f)).fillMaxHeight().background(if (here) Th.bg else Th.accent))
                        }
                    }
                    if (here) Box(Modifier.padding(start = fs * 0.6f).height(fs * 2.1f).clip(androidx.compose.foundation.shape.RoundedCornerShape(50)).background(Th.bg).padding(horizontal = fs * 0.8f), contentAlignment = Alignment.Center) {
                        Text("Options  ▶", color = Th.text, fontSize = fsp(0.95f), fontWeight = FontWeight.Bold)
                    }
                }
            }
        }
    }
    m.recMenu?.let { opts ->
        Box(Modifier.fillMaxSize().background(Color(0xB0000000)), contentAlignment = Alignment.Center) {
            Column(Modifier.widthIn(max = fs * 28.8f).fillMaxWidth().clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(Th.surface).padding(fs * 1.5f), verticalArrangement = Arrangement.spacedBy(fs * 0.35f)) {
                files.getOrNull(m.recIdx)?.let { Text(Recorder.title(it), color = Th.muted, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis) }
                opts.forEachIndexed { i, (id, label) ->
                    val here = i == m.recMenuIdx
                    val danger = id == "delete" || id.startsWith("older") || id == "all"
                    Box(Modifier.fillMaxWidth().height(fs * 2.8f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (here) Th.accent else Color.Transparent).padding(horizontal = fs * 0.9f), contentAlignment = Alignment.CenterStart) {
                        Text(label, color = if (here) Th.bg else if (danger) Th.warn else Th.text, fontSize = fsp(1.1f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
        }
    }
    }
}
