package app.armchair.tv

import android.content.Context
import android.util.Log
import okhttp3.Request
import java.io.File
import java.io.OutputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.net.URI
import java.util.concurrent.Executors

/** Which parts of the channel are still to be fetched: each until it is saved, or has failed [tries] times. */
class Wanted(private val tries: Int) {
    private val seen = HashSet<String>()
    private val failures = HashMap<String, Int>()
    operator fun contains(u: String) = u !in seen
    fun done(u: String) { seen += u; failures.remove(u) }
    /** Whether to try [u] again. */
    fun failed(u: String): Boolean {
        val n = (failures[u] ?: 0) + 1
        if (n < tries) { failures[u] = n; return true }
        done(u); return false
    }
}

/**
 * Rewinding live TV: a small server on this device that follows a live HLS channel, keeps the last
 * [windowMs] of it on disk, and gives the player a playlist that covers all of it. The player then
 * pauses and rewinds inside that playlist like any seekable stream.
 *
 * Only plain HLS (.m3u8 with MPEG-TS segments) is supported. For anything else the first request
 * fails and the player falls back to the channel's own address.
 */
class TimeShift(private val upstream: String, private val windowMs: Long, private val dir: File) {
    private class Seg(val idx: Long, val durMs: Long, val startWall: Long, val file: File) { val bytes = file.length() }

    private val segs = ArrayList<Seg>()
    private var bytes = 0L
    private val wanted = Wanted(3)
    private var nextIdx = 0L
    private var mediaUrl = ""
    private var targetMs = 6000L
    @Volatile private var failed = false
    @Volatile private var running = true
    private lateinit var server: ServerSocket
    private val pool = Executors.newCachedThreadPool()
    private var upAuth: String? = null
    @Volatile private var poll: Thread? = null
    /** The request to the provider being answered now. */
    @Volatile private var call: okhttp3.Call? = null

    val url: String get() = "http://127.0.0.1:${server.localPort}/live.m3u8"

    /** Wall-clock time of the oldest part still kept. */
    fun windowStartWall(): Long = synchronized(segs) { segs.firstOrNull()?.startWall ?: System.currentTimeMillis() }
    fun wallAt(positionMs: Long): Long = windowStartWall() + positionMs
    /** Copies the kept parts from the one holding [wall] on, then each new one as it arrives, into [out] - a recording made from the copy that is
     *  already being kept (no connection of its own) - until [stop] says so or this ends. [onBytes] gets the running total. */
    fun copyFrom(wall: Long, out: OutputStream, onBytes: (Long) -> Unit, stop: () -> Boolean) {
        var idx = synchronized(segs) { (segs.lastOrNull { it.startWall <= wall } ?: segs.firstOrNull())?.idx } ?: -1L
        var total = 0L
        val buf = ByteArray(64 * 1024)
        while (running && !failed && !stop()) {
            val s = synchronized(segs) { if (idx < 0) segs.firstOrNull() else (segs.firstOrNull { it.idx == idx } ?: segs.firstOrNull { it.idx > idx }) }
            if (s == null) { try { Thread.sleep(400) } catch (_: InterruptedException) { return }; continue }
            idx = s.idx + 1
            try {
                s.file.inputStream().use { i ->
                    while (true) { val n = i.read(buf); if (n < 0) break; out.write(buf, 0, n); total += n }
                }
                onBytes(total)
            } catch (_: java.io.FileNotFoundException) { }      // let go of while being read: carry on with the next
        }
    }

    fun keptMs(): Long = synchronized(segs) { segs.sumOf { it.durMs } }

    fun start(): TimeShift {
        dir.mkdirs()
        val (clean, basic) = splitAuth(upstream)
        mediaUrl = clean; upAuth = basic
        server = ServerSocket(0, 16, InetAddress.getByName("127.0.0.1"))
        pool.execute { acceptLoop() }
        poll = Thread({ pollLoop() }, "timeshift-poll").apply { isDaemon = true; priority = Thread.NORM_PRIORITY - 1; start() }
        return this
    }

    fun stop() {
        running = false
        Thread({
            try { server.close() } catch (_: Exception) {}
            poll?.interrupt()
            call?.cancel()
            pool.shutdownNow()
            poll?.join()      // it can still be writing a part
            dir.deleteRecursively()
        }, "timeshift-stop").start()
    }

    private fun get(u: String): okhttp3.Response {
        val b = Request.Builder().url(u).header("User-Agent", Http.userAgent)
        upAuth?.let { b.header("Authorization", it) }
        val c = Http.client.newCall(b.build()); call = c
        if (!running) c.cancel()
        return c.execute()
    }

    // ---- following the channel -------------------------------------------------------------

    private fun pollLoop() {
        var errors = 0
        while (running) {
            try {
                val text = get(mediaUrl).use { r -> if (!r.isSuccessful) error("HTTP ${r.code}"); r.body?.string().orEmpty() }
                if (text.contains("#EXT-X-STREAM-INF")) { mediaUrl = pickVariant(text); continue }
                if (text.contains("#EXT-X-MAP")) { failed = true; Log.w("Armchair", "timeshift: fMP4 stream, not supported"); return }
                ingest(text)
                errors = 0
            } catch (e: Exception) {
                if (!running) return
                Log.w("Armchair", "timeshift poll: ${e.message}")
                if (++errors >= 5 && segs.isEmpty()) { failed = true; return }
            }
            try { Thread.sleep((targetMs / 2).coerceIn(1000L, 4000L)) } catch (_: InterruptedException) { return }
        }
    }

    /** From a master playlist, the highest-bandwidth variant. */
    private fun pickVariant(text: String): String {
        var best = ""; var bw = -1L
        val lines = text.lines()
        for (i in lines.indices) {
            if (!lines[i].startsWith("#EXT-X-STREAM-INF")) continue
            val b = Regex("BANDWIDTH=(\\d+)").find(lines[i])?.groupValues?.get(1)?.toLongOrNull() ?: 0L
            val u = lines.drop(i + 1).firstOrNull { it.isNotBlank() && !it.startsWith("#") } ?: continue
            if (b > bw) { bw = b; best = u.trim() }
        }
        if (best.isEmpty()) error("no variant")
        return URI(mediaUrl).resolve(best).toString()
    }

    private fun ingest(text: String) {
        val found = ArrayList<Pair<String, Long>>()
        var dur = 0L
        for (line in text.lines()) {
            val l = line.trim()
            when {
                l.startsWith("#EXT-X-TARGETDURATION:") -> targetMs = (l.substringAfter(':').toDoubleOrNull() ?: 6.0).times(1000).toLong()
                l.startsWith("#EXTINF:") -> dur = ((l.substringAfter(':').substringBefore(',').toDoubleOrNull() ?: 0.0) * 1000).toLong()
                l.isNotEmpty() && !l.startsWith("#") -> { found += URI(mediaUrl).resolve(l).toString() to dur; dur = 0 }
            }
        }
        val fresh = found.filter { it.first in wanted }
        if (fresh.isEmpty()) return
        val now = System.currentTimeMillis()
        // the first batch ends about now; later ones follow on from the last kept part
        var t = synchronized(segs) { segs.lastOrNull()?.let { it.startWall + it.durMs } } ?: (now - fresh.sumOf { it.second.coerceAtLeast(1000L) })
        // fetch before listing, so a part is always there when the player asks for it
        for ((u, d) in fresh) {
            if (!running) return
            synchronized(segs) { trim() }
            val dur = d.coerceAtLeast(1000L)
            val idx = nextIdx
            val f = File(dir, "$idx.ts")
            try {
                get(u).use { r ->
                    if (!r.isSuccessful) error("HTTP ${r.code}")
                    r.body!!.byteStream().use { i -> f.outputStream().use { o -> i.copyTo(o) } }
                }
            } catch (e: Exception) {
                f.delete()
                if (!running) return
                Log.w("Armchair", "timeshift part $idx: ${e.message}")
                if (wanted.failed(u)) return      // again at the next look, before the parts after it
                t += dur
                continue
            }
            wanted.done(u); nextIdx++
            synchronized(segs) { val s = Seg(idx, dur, t, f); segs += s; bytes += s.bytes; trim() }
            t += dur
        }
    }

    private fun trim() {
        val room = spaceFor(bytes, dir.usableSpace)
        while (segs.size > 2 && (segs.sumOf { it.durMs } > windowMs || bytes > room)) { val s = segs.removeAt(0); bytes -= s.bytes; s.file.delete() }
    }

    // ---- serving the player ----------------------------------------------------------------

    private fun acceptLoop() {
        while (running) {
            val c = try { server.accept() } catch (_: Exception) { return }
            try { pool.execute { try { handle(c) } catch (e: Exception) { if (running) Log.w("Armchair", "timeshift answer: ${e.message}") } } } catch (_: Exception) { try { c.close() } catch (_: Exception) {} }
        }
    }

    private fun handle(c: Socket) {
        c.use {
            val inp = c.getInputStream().bufferedReader()
            val req = inp.readLine() ?: return
            while (true) { val h = inp.readLine() ?: break; if (h.isEmpty()) break }
            val path = req.split(' ').getOrNull(1) ?: return
            val out = c.getOutputStream()
            when {
                path.startsWith("/live.m3u8") -> playlist(out)
                path.startsWith("/seg/") -> part(out, path.removePrefix("/seg/").substringBefore('.').toLongOrNull() ?: -1L)
                else -> reply(out, 404, "text/plain", "no".toByteArray())
            }
        }
    }

    private fun playlist(out: OutputStream) {
        // give the first request a moment: the first parts are still being fetched
        var waited = 0
        while (running && !failed && synchronized(segs) { segs.size } < 2 && waited < 15000) { Thread.sleep(250); waited += 250 }
        val list = synchronized(segs) { ArrayList(segs) }
        if (failed || list.isEmpty()) { reply(out, 503, "text/plain", "not available".toByteArray()); return }
        val sb = StringBuilder("#EXTM3U\n#EXT-X-VERSION:3\n")
        sb.append("#EXT-X-TARGETDURATION:").append(((list.maxOf { it.durMs } + 999) / 1000).coerceAtLeast(1)).append('\n')
        sb.append("#EXT-X-MEDIA-SEQUENCE:").append(list.first().idx).append('\n')
        for (s in list) sb.append("#EXTINF:").append("%.3f".format(java.util.Locale.US, s.durMs / 1000.0)).append(",\n/seg/").append(s.idx).append(".ts\n")
        reply(out, 200, "application/vnd.apple.mpegurl", sb.toString().toByteArray())
    }

    private fun part(out: OutputStream, idx: Long) {
        val s = synchronized(segs) { segs.firstOrNull { it.idx == idx } }
        val f = s?.file
        if (f == null || !f.exists()) { reply(out, 404, "text/plain", "gone".toByteArray()); return }
        out.write("HTTP/1.1 200 OK\r\nContent-Type: video/mp2t\r\nContent-Length: ${f.length()}\r\nConnection: close\r\n\r\n".toByteArray())
        f.inputStream().use { it.copyTo(out) }
        out.flush()
    }

    private fun reply(out: OutputStream, code: Int, type: String, body: ByteArray) {
        out.write("HTTP/1.1 $code X\r\nContent-Type: $type\r\nContent-Length: ${body.size}\r\nConnection: close\r\nCache-Control: no-cache\r\n\r\n".toByteArray())
        out.write(body); out.flush()
    }

    companion object {
        /** Always left free: below about this much, Android begins to clear apps' caches, this one among them. */
        const val SPARE = 500L * 1024 * 1024
        /** How many bytes of parts to keep, with [kept] kept now and [free] still free on the storage. */
        fun spaceFor(kept: Long, free: Long): Long = maxOf(0L, kept + free - SPARE)
        /** What a run that was killed left behind: kept rewind parts, and the download kept for recordings. */
        fun leftovers(cacheDir: File): List<File> = listOf("timeshift", "recbuf").flatMap { File(cacheDir, it).listFiles()?.toList() ?: emptyList() }
        fun create(ctx: Context, upstream: String, windowMs: Long): TimeShift =
            TimeShift(upstream, windowMs, File(ctx.cacheDir, "timeshift/" + System.nanoTime())).start()
    }
}
