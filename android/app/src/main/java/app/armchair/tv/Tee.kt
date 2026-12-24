package app.armchair.tv

import androidx.media3.datasource.DataSink
import androidx.media3.datasource.DataSource
import androidx.media3.datasource.DataSpec
import androidx.media3.datasource.TeeDataSource

/**
 * Where a player's downloaded bytes can be copied to a recording file. A recording made this way is the very stream being watched, over the
 * connection the player already has: no second connection to the provider (a second one is refused or cuts the first on most accounts), and
 * the recording is where the viewer is, not ahead of it.
 */
class RecTap {
    @Volatile var out: java.io.OutputStream? = null
    @Volatile var bytes = 0L
    /** True from the moment a recording starts until its first bytes are written (they are lined up on a transport-stream packet). */
    @Volatile var fresh = false
    /** Holds back a recording's first bytes until a key frame (see [KeyframeStart]); null once the file is under way. */
    var kf: KeyframeStart? = null
    val lock = Any()
    /** How much of the most recent download to keep (0 = none). The player downloads well ahead of the picture, so a recording started now
     *  begins with what was downloaded a little before, to start where the viewer is. */
    @Volatile var keep = 0
    /** A small box keeps what it downloads on disk instead of in memory. */
    @Volatile var disk: DiskRing? = null
    private val ring = java.util.ArrayDeque<ByteArray>()
    private var ringBytes = 0
    fun remember(b: ByteArray, off: Int, len: Int) {
        disk?.let { it.add(b, off, len); return }
        if (keep <= 0) return
        synchronized(lock) {
            ring.add(b.copyOfRange(off, off + len)); ringBytes += len
            while (ringBytes > keep && ring.size > 1) ringBytes -= ring.removeFirst().size
        }
    }
    /** The last [n] bytes remembered, from a whole transport-stream packet; call with [lock] held. */
    fun recent(n: Long): ByteArray {
        if (n <= 0 || ringBytes == 0) return ByteArray(0)
        val want = minOf(n, ringBytes.toLong()).toInt()
        val all = java.io.ByteArrayOutputStream(ringBytes)
        for (c in ring) all.write(c, 0, c.size)
        val a = all.toByteArray()
        var from = a.size - want
        for (i in from until minOf(from + 188, a.size)) {
            if (a[i].toInt() == 0x47 && (i + 188 >= a.size || a[i + 188].toInt() == 0x47)) { from = i; break }
        }
        return a.copyOfRange(from, a.size)
    }
    /** How many bytes of recent download are held, from memory or disk. */
    fun held(): Long = disk?.size() ?: synchronized(lock) { ringBytes.toLong() }
    /** Hands the last [want] bytes held, from a whole packet on, to [emit] in pieces; returns how many. */
    fun stream(want: Long, emit: (ByteArray, Int, Int) -> Unit): Long {
        disk?.let { return it.stream(want, emit) }
        val a = recent(want); if (a.isNotEmpty()) emit(a, 0, a.size); return a.size.toLong()
    }
    fun close() { disk?.close(); disk = null; forget() }
    fun forget() { synchronized(lock) { ring.clear(); ringBytes = 0 } }
}

/** Gives [tap] somewhere to keep recent download for a recording to start from: memory on a normal box, a few files on a small one (which has no
 *  memory to spare); let go of when [player] is released. */
fun armRing(ctx: android.content.Context, player: androidx.media3.exoplayer.ExoPlayer, tap: RecTap) {
    if (Th.lowEnd) tap.disk = DiskRing(java.io.File(ctx.cacheDir, "recbuf/" + System.nanoTime()), 48L * 1024 * 1024)
    else tap.keep = 40 * 1024 * 1024
    player.addAnalyticsListener(object : androidx.media3.exoplayer.analytics.AnalyticsListener {
        override fun onPlayerReleased(eventTime: androidx.media3.exoplayer.analytics.AnalyticsListener.EventTime) { tap.close() }
    })
}

/** The last [cap] bytes of a download, kept in a few files of 4 MB that are let go of oldest first. */
class DiskRing(private val dir: java.io.File, private val cap: Long) {
    private class Part(val f: java.io.File) { var n = 0L }
    private val parts = ArrayList<Part>()
    private var cur: java.io.OutputStream? = null
    private var total = 0L
    private var seq = 0
    private var dead = false
    init { try { dir.deleteRecursively(); dir.mkdirs() } catch (_: Exception) {} }

    @Synchronized fun size(): Long = total

    @Synchronized fun add(b: ByteArray, off: Int, len: Int) {
        if (dead) return
        try {
            if (cur == null || parts.isEmpty() || parts.last().n >= 4L * 1024 * 1024) {
                cur?.close()
                val np = Part(java.io.File(dir, "${seq++}.bin")); parts += np
                cur = java.io.BufferedOutputStream(java.io.FileOutputStream(np.f), 64 * 1024)
                while (total > cap && parts.size > 1) { val old = parts.removeAt(0); total -= old.n; old.f.delete() }
            }
            val p = parts.last()
            cur!!.write(b, off, len); p.n += len; total += len
        } catch (_: Exception) { dead = true }
    }

    @Synchronized fun stream(want: Long, emit: (ByteArray, Int, Int) -> Unit): Long {
        if (dead || total == 0L) return 0L
        try { cur?.flush() } catch (_: Exception) { return 0L }
        var skip = (total - minOf(want, total))
        var sent = 0L; var first = true
        val buf = ByteArray(256 * 1024)
        for (p in parts) {
            if (skip >= p.n) { skip -= p.n; continue }
            java.io.FileInputStream(p.f).use { i ->
                if (skip > 0) { i.skip(skip); skip = 0 }
                while (true) {
                    val n = i.read(buf); if (n <= 0) break
                    var o = 0
                    if (first) {          // start on a whole packet
                        first = false
                        for (k in 0 until minOf(188, n)) if (buf[k].toInt() == 0x47 && (k + 188 >= n || buf[k + 188].toInt() == 0x47)) { o = k; break }
                    }
                    emit(buf, o, n - o); sent += n - o
                }
            }
        }
        return sent
    }

    @Synchronized fun close() { dead = true; try { cur?.close() } catch (_: Exception) {}; cur = null; try { dir.deleteRecursively() } catch (_: Exception) {} }
}

/** Copies what one data source reads into the tap, except playlists, keys and subtitles (only the media itself makes a playable file). */
private class TapSink(private val tap: RecTap) : DataSink {
    private var media = false
    private var first = false
    private var atStart = false
    override fun open(dataSpec: DataSpec) {
        val u = dataSpec.uri.toString().lowercase()
        // playlists, keys and subtitles are not media; a few bytes only is a key or similar, whatever the address looks like
        media = !(u.contains(".m3u") || u.contains(".key") || u.contains(".vtt") || u.contains(".srt")) && !(dataSpec.length in 1..256)
        first = true; atStart = dataSpec.position == 0L
    }
    override fun write(buffer: ByteArray, offset: Int, length: Int) {
        if (length <= 0) return
        if (first) {
            first = false
            // a playlist served from an address with no tell-tale name starts with text, never with a media packet
            if (atStart && buffer[offset].toInt().let { it == 0x23 || it == 0x3C || it == 0x7B }) media = false
        }
        if (!media) return
        try {
            synchronized(tap.lock) {
                val o = tap.out
                if (o == null) { tap.remember(buffer, offset, length); return }      // not recording: kept for a recording to start from
                var off = offset; var len = length
                if (tap.fresh) {
                    // recording began part-way through a packet: start on the next packet so the file opens cleanly
                    tap.fresh = false
                    for (i in 0 until minOf(188, length)) {
                        if (buffer[offset + i].toInt() == 0x47 && (offset + i + 188 >= offset + length || buffer[offset + i + 188].toInt() == 0x47)) { off = offset + i; len = length - i; break }
                    }
                }
                val k = tap.kf
                if (k == null) { o.write(buffer, off, len); tap.bytes += len }
                else {
                    val r = k.feed(buffer, off, len)
                    if (k.done) tap.kf = null
                    if (r.isNotEmpty()) { o.write(r); tap.bytes += r.size }
                }
            }
        } catch (_: Exception) { tap.out = null }
    }
    override fun close() { media = false }
}

/** [inner] reading as before, with a copy of the media bytes going to [tap] whenever it has somewhere to write. */
fun teeFactory(inner: DataSource.Factory, tap: RecTap): DataSource.Factory = DataSource.Factory { TeeDataSource(inner.createDataSource(), TapSink(tap)) }

private const val TSP = 188

private fun pid(b: ByteArray, o: Int) = ((b[o + 1].toInt() and 0x1F) shl 8) or (b[o + 2].toInt() and 0xFF)

/** The packet starts a payload unit and its adaptation field says a decoder can start here: on a video PID, a key frame. */
private fun randomAccess(b: ByteArray, o: Int): Boolean {
    if ((b[o + 1].toInt() and 0x40) == 0 || (b[o + 3].toInt() and 0x20) == 0) return false
    return (b[o + 4].toInt() and 0xFF) > 0 && (b[o + 5].toInt() and 0x40) != 0
}

/** Where the PSI section (PAT or PMT) a single packet starts lies, as indexes into [b]; null when it is not that table. */
private fun section(b: ByteArray, o: Int, table: Int): IntRange? {
    if ((b[o + 1].toInt() and 0x40) == 0) return null
    var i = 4
    if ((b[o + 3].toInt() and 0x20) != 0) i += 1 + (b[o + 4].toInt() and 0xFF)
    if (i >= TSP) return null
    i += 1 + (b[o + i].toInt() and 0xFF)                    // the pointer field
    if (i + 3 > TSP || (b[o + i].toInt() and 0xFF) != table) return null
    val length = ((b[o + i + 1].toInt() and 0x0F) shl 8) or (b[o + i + 2].toInt() and 0xFF)
    val end = i + 3 + length - 4                            // without the CRC
    return if (end <= TSP) (o + i) until (o + end) else null
}

private fun patPids(b: ByteArray, o: Int): HashSet<Int> {
    val out = HashSet<Int>()
    val r = section(b, o, 0x00) ?: return out
    var j = r.first + 8
    while (j < r.last + 1 - 3) {
        if ((((b[j].toInt() and 0xFF) shl 8) or (b[j + 1].toInt() and 0xFF)) != 0) out.add(((b[j + 2].toInt() and 0x1F) shl 8) or (b[j + 3].toInt() and 0xFF))
        j += 4
    }
    return out
}

// MPEG-1/2, MPEG-4 part 2, H.264, its SVC/MVC, HEVC, VVC, AVS, VC-1.
private val VIDEO_TYPES = setOf(0x01, 0x02, 0x10, 0x1B, 0x1F, 0x20, 0x24, 0x33, 0x42, 0xEA)

private fun videoPids(b: ByteArray, o: Int): HashSet<Int>? {
    val r = section(b, o, 0x02) ?: return null
    val s = r.first; val len = r.last + 1 - r.first
    if (len < 12) return null
    val out = HashSet<Int>()
    var j = 12 + (((b[s + 10].toInt() and 0x0F) shl 8) or (b[s + 11].toInt() and 0xFF))
    while (j + 5 <= len) {
        val type = b[s + j].toInt() and 0xFF
        if (type in VIDEO_TYPES) out.add(((b[s + j + 1].toInt() and 0x1F) shl 8) or (b[s + j + 2].toInt() and 0xFF))
        j += 5 + (((b[s + j + 3].toInt() and 0x0F) shl 8) or (b[s + j + 4].toInt() and 0xFF))
    }
    return out
}

/**
 * What a recording writes first: from a key frame of the video on, with the stream's PAT and PMT before it, so the file plays from its first
 * frame (one that begins between key frames shows nothing, or grey, until the next). [target] is a byte offset into what is fed first: the
 * file starts at the last key frame at or before it (the picture the viewer is on), or the first one after when there is none; -1 means the
 * first key frame. A stream that shows none within 16 MB, or is not on packet boundaries, is written whole.
 */
class KeyframeStart(private val target: Int = -1) {
    var done = false; private set
    private var buf = ByteArray(1 shl 20)
    private var n = 0
    private var scanned = 0
    private var pat: ByteArray? = null
    private var pmtPids = HashSet<Int>()
    private val pmts = LinkedHashMap<Int, ByteArray>()
    private var video = HashSet<Int>()
    private var cand = -1
    private var candHead = ByteArray(0)

    private fun head(): ByteArray {
        val o = java.io.ByteArrayOutputStream()
        pat?.let { o.write(it) }
        for (p in pmts.values) o.write(p)
        return o.toByteArray()
    }
    private fun choose(at: Int, head: ByteArray): ByteArray {
        done = true
        val out = ByteArray(head.size + n - at)
        System.arraycopy(head, 0, out, 0, head.size); System.arraycopy(buf, at, out, head.size, n - at)
        buf = ByteArray(0); n = 0
        return out
    }
    private fun giveUp(): ByteArray { done = true; val r = buf.copyOf(n); buf = ByteArray(0); n = 0; return r }

    /** Takes the next bytes; returns what is to be written now (nothing while still waiting for a key frame). */
    fun feed(src: ByteArray, off: Int, len: Int): ByteArray {
        if (done) return src.copyOfRange(off, off + len)
        if (n + len > buf.size) buf = buf.copyOf(maxOf(buf.size * 2, n + len))
        System.arraycopy(src, off, buf, n, len); n += len
        val end = n / TSP * TSP
        var o = scanned
        while (o < end) {
            if (buf[o].toInt() != 0x47) return giveUp()
            val p = pid(buf, o)
            if (p == 0) {
                pat = buf.copyOfRange(o, o + TSP)
                val ids = patPids(buf, o); if (ids.isNotEmpty()) pmtPids = ids
            } else if (p in pmtPids) {
                val v = videoPids(buf, o)
                if (v != null) { pmts[p] = buf.copyOfRange(o, o + TSP); video = v }
            } else if (pmts.isNotEmpty() && randomAccess(buf, o) && (video.isEmpty() || p in video)) {
                if (target < 0) return choose(o, head())
                if (o <= target) { cand = o; candHead = head() }
                else return if (cand >= 0) choose(cand, candHead) else choose(o, head())
            }
            o += TSP
        }
        scanned = end
        return if (n > 16 * 1024 * 1024) giveUp() else ByteArray(0)
    }

    /** The recording ends before a key frame was found: what is held, as it is. */
    fun flush(): ByteArray = if (done) ByteArray(0) else giveUp()
}
