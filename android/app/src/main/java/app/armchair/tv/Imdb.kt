package app.armchair.tv

import java.io.File
import java.io.InputStream
import java.io.RandomAccessFile
import java.util.zip.GZIPInputStream

/**
 * IMDb ratings from IMDb's own free data files (datasets.imdbws.com). IMDb offers them for personal, non-commercial use.
 * The app downloads them itself (no web service in between):
 *  - title.ratings.tsv.gz becomes "title number -> rating", 8 bytes a title, sorted, searched on disk (a binary search), so the ratings
 *    take almost no memory;
 *  - title.basics.tsv.gz (names and years; big, because it has every episode) is read as it arrives and only films and shows that have a
 *    rating are kept, as 16-byte records sorted by a hash of the name. A provider's title is then matched on the device by name, year and
 *    kind, with no web request at all.
 * Titles that cannot be matched that way are asked of TMDB (see [Tmdb.Client.imdbId]) once, and the answer is kept on disk ([appendSaved]).
 */
object Imdb {
    const val URL = "https://datasets.imdbws.com/title.ratings.tsv.gz"
    const val TITLES_URL = "https://datasets.imdbws.com/title.basics.tsv.gz"
    const val STALE_MS = 30L * 86_400_000       // the files change daily; a month old is plenty for a rating
    private const val MIN_ROWS = 100_000        // fewer titles than this: not the real file
    private const val MIN_VOTES = 100L          // fewer votes than this and the rating means nothing (and the title is probably another one)

    /** "tt0111161" -> 111161; 0 when it is not an IMDb title number. */
    fun ttNumber(s: String): Long {
        if (s.length < 3 || s[0] != 't' || s[1] != 't') return 0
        var n = 0L
        for (i in 2 until s.length) { val c = s[i]; if (c !in '0'..'9') return 0; n = n * 10 + (c - '0'); if (n > 0xFFFFFFFFL) return 0 }
        return n
    }
    private fun ttString(id: Long) = "tt" + id.toString().padStart(7, '0')

    private fun pack(id: Long, tenths: Int): Long = (id shl 16) or (tenths.toLong() and 0xFFFF)

    // ---- reading the data files a line at a time, without making a String for every line (the title list has millions)

    /** Calls [f] with each line's bytes (the array is reused, so [f] must not keep it); lines are cut at [max] bytes. */
    private inline fun eachLine(input: InputStream, max: Int, f: (ByteArray, Int) -> Unit) {
        val buf = ByteArray(64 * 1024); val line = ByteArray(max); var n = 0
        while (true) {
            val r = input.read(buf); if (r < 0) break
            for (i in 0 until r) {
                val c = buf[i]
                if (c == '\n'.code.toByte()) { f(line, if (n > 0 && line[n - 1] == '\r'.code.toByte()) n - 1 else n); n = 0 }
                else if (n < max) line[n++] = c
            }
        }
        if (n > 0) f(line, if (line[n - 1] == '\r'.code.toByte()) n - 1 else n)
    }
    private fun tab(b: ByteArray, from: Int, end: Int): Int { var i = from; while (i < end) { if (b[i] == '\t'.code.toByte()) return i; i++ }; return -1 }
    private fun number(b: ByteArray, from: Int, to: Int): Long {      // digits only; -1 when it is not a whole number
        if (to <= from || to - from > 12) return -1
        var n = 0L; for (i in from until to) { val c = b[i].toInt(); if (c < '0'.code || c > '9'.code) return -1; n = n * 10 + (c - '0'.code) }
        return n
    }
    private fun ttOf(b: ByteArray, from: Int, to: Int): Long {
        if (to - from < 3 || b[from] != 't'.code.toByte() || b[from + 1] != 't'.code.toByte()) return 0
        val n = number(b, from + 2, to); return if (n in 1..0xFFFFFFFFL) n else 0
    }
    private fun tenths(b: ByteArray, from: Int, to: Int): Int {       // "8.3" -> 83; -1 when it is not a rating from 0 to 10
        var whole = 0; var frac = 0; var i = from; var digits = 0
        while (i < to && b[i] != '.'.code.toByte()) { val c = b[i].toInt() - '0'.code; if (c !in 0..9) return -1; whole = whole * 10 + c; digits++; i++ }
        if (digits == 0 || digits > 2) return -1
        if (i < to) { i++; if (i < to) { val c = b[i].toInt() - '0'.code; if (c !in 0..9) return -1; frac = c } }
        val t = whole * 10 + frac
        return if (t > 100) -1 else t
    }
    private fun same(b: ByteArray, from: Int, to: Int, w: String): Boolean {
        if (to - from != w.length) return false
        for (i in w.indices) if (b[from + i] != w[i].code.toByte()) return false
        return true
    }

    /** The comparison form of a name: lower case, letters and digits only ("&" read as "and"), so punctuation and spacing do not matter. */
    fun loose(s: String): String = buildString {
        for (c in s) when {
            c in 'A'..'Z' -> append(c + 32)
            c in 'a'..'z' || c in '0'..'9' || c.code >= 0x80 -> append(c)
            c == '&' -> append("and")
        }
    }
    /**
     * A provider often adds a second name in brackets at the end: "Crappy Birthday to You (Felicidades)". Neither the whole text nor its
     * bracketed part need be what IMDb calls the title, so the names worth trying are: as given, without the bracketed part, and the
     * bracketed part alone.
     */
    fun variants(title: String): List<String> {
        val out = arrayListOf(title)
        val t = title.trim()
        if (t.length > 3 && t.endsWith(")")) {
            val p = t.lastIndexOf('(')
            if (p > 0) {
                val head = t.substring(0, p).trim(); val inner = t.substring(p + 1, t.length - 1).trim()
                if (head.isNotEmpty()) out.add(head)
                if (inner.length >= 2) out.add(inner)
            }
        }
        return out
    }
    private fun hash(l: String): Long {      // FNV-1a, 63 bits (so records sort the same signed or not)
        var h = -3750763034362895579L          // 14695981039346656037 as a signed number
        for (c in l) { h = (h xor c.code.toLong()) * 1099511628211L }
        return h and Long.MAX_VALUE
    }
    /** One record: the title (30 bits), year (11, 0 = unknown), kind (1: show) and votes (22, capped), in one number. */
    private fun packTitle(id: Long, year: Int, show: Boolean, votes: Long): Long =
        ((id and 0x3FFFFFFFL) shl 34) or ((year.toLong() and 0x7FF) shl 23) or ((if (show) 1L else 0L) shl 22) or minOf(votes, 0x3FFFFFL)

    class Info(val id: Long, val year: Int, val show: Boolean, val votes: Long)
    private fun unpack(v: Long) = Info(v ushr 34, ((v ushr 23) and 0x7FF).toInt(), ((v ushr 22) and 1L) == 1L, v and 0x3FFFFFL)

    private fun writeLongs(out: File, n: Int, per: Int, a: LongArray, b: LongArray?): String {
        val tmp = File(out.parentFile, out.name + ".tmp")
        try {
            tmp.parentFile?.mkdirs()
            tmp.outputStream().buffered(64 * 1024).use { o ->
                val buf = ByteArray(8 * per)
                for (i in 0 until n) {
                    for (k in 0 until 8) buf[k] = ((a[i] ushr (8 * k)) and 0xFF).toByte()
                    if (per == 2) for (k in 0 until 8) buf[8 + k] = ((b!![i] ushr (8 * k)) and 0xFF).toByte()
                    o.write(buf)
                }
            }
            if (!tmp.renameTo(out)) { out.delete(); if (!tmp.renameTo(out)) return "the file could not be saved" }
        } catch (e: java.io.IOException) { tmp.delete(); return "the file could not be saved: ${e.message}" }
        return ""
    }

    /** What the ratings file gave: [error] ("" when it worked) and, for the title list, each title's vote count (title in the high 32 bits). */
    class Built(val error: String, val votes: LongArray)

    /** Reads the ratings file's gzip bytes straight off [input] and writes the small sorted file [out]. */
    fun build(input: InputStream, out: File): Built {
        var rows = LongArray(1 shl 20); var votes = LongArray(1 shl 20); var n = 0
        try {
            GZIPInputStream(input, 64 * 1024).use { gz ->
                eachLine(gz, 200) { b, len ->
                    val a = tab(b, 0, len)
                    if (a > 0) {
                        val id = ttOf(b, 0, a)
                        if (id != 0L) {                                           // the header, or something that is not a title
                            val e = tab(b, a + 1, len)
                            val t = tenths(b, a + 1, if (e < 0) len else e)
                            if (t >= 0) {
                                if (n == rows.size) { rows = rows.copyOf(n * 2); votes = votes.copyOf(n * 2) }
                                rows[n] = pack(id, t)
                                val v = if (e < 0) 0L else number(b, e + 1, len)
                                votes[n] = (id shl 32) or minOf(maxOf(v, 0L), 0xFFFFFFFFL)
                                n++
                            }
                        }
                    }
                }
            }
        } catch (e: java.io.IOException) { return Built("the IMDb file did not unpack: ${e.message}", LongArray(0)) }
        if (n < MIN_ROWS) return Built("the IMDb file held too few ratings ($n)", LongArray(0))
        java.util.Arrays.sort(rows, 0, n); java.util.Arrays.sort(votes, 0, n)
        // one entry a title (the lists are sorted, so repeats sit together)
        var m = 0; var last = -1L
        for (i in 0 until n) { val id = rows[i] ushr 16; if (id == last) continue; last = id; rows[m++] = rows[i] }
        var m2 = 0; last = -1L
        for (i in 0 until n) { val id = votes[i] ushr 32; if (id == last) continue; last = id; votes[m2++] = votes[i] }
        val err = writeLongs(out, m, 1, rows, null)
        return Built(if (err.isEmpty()) "" else "the ratings could not be saved", votes.copyOf(m2))
    }

    /** Reads the title list's gzip bytes off [input] (as they arrive) and writes the sorted name file [out]. "" when done. */
    fun buildTitles(input: InputStream, votes: LongArray, out: File): String {
        var hs = LongArray(1 shl 20); var ps = LongArray(1 shl 20); var n = 0
        fun add(h: Long, p: Long) { if (n == hs.size) { hs = hs.copyOf(n * 2); ps = ps.copyOf(n * 2) }; hs[n] = h; ps[n] = p; n++ }
        try {
            GZIPInputStream(input, 64 * 1024).use { gz ->
                // tconst | titleType | primaryTitle | originalTitle | isAdult | startYear | ...
                eachLine(gz, 1000) { b, len ->
                    val t0 = tab(b, 0, len)
                    val t1 = if (t0 < 0) -1 else tab(b, t0 + 1, len)
                    if (t1 > 0) {
                        val show = when {
                            same(b, t0 + 1, t1, "movie") || same(b, t0 + 1, t1, "tvMovie") -> 0
                            same(b, t0 + 1, t1, "tvSeries") || same(b, t0 + 1, t1, "tvMiniSeries") -> 1
                            else -> -1
                        }
                        if (show >= 0) {
                            val t2 = tab(b, t1 + 1, len); val t3 = if (t2 < 0) -1 else tab(b, t2 + 1, len)
                            val t4 = if (t3 < 0) -1 else tab(b, t3 + 1, len); val t5 = if (t4 < 0) -1 else tab(b, t4 + 1, len)
                            val id = if (t5 < 0) 0L else ttOf(b, 0, t0)
                            if (id != 0L) {
                                // the vote count (and so whether it has a rating at all)
                                var lo = 0; var hi = votes.size - 1; var v = -1L
                                while (lo <= hi) { val mid = (lo + hi) ushr 1; val x = votes[mid] ushr 32
                                    if (x == id) { v = votes[mid] and 0xFFFFFFFFL; break }; if (x < id) lo = mid + 1 else hi = mid - 1 }
                                if (v >= 0) {
                                    val y = number(b, t4 + 1, t5)
                                    val packed = packTitle(id, if (y in 1000..2100) y.toInt() else 0, show == 1, v)
                                    val primary = loose(String(b, t1 + 1, t2 - t1 - 1, Charsets.UTF_8))
                                    val original = loose(String(b, t2 + 1, t3 - t2 - 1, Charsets.UTF_8))
                                    if (primary.isNotEmpty()) add(hash(primary), packed)
                                    if (original.isNotEmpty() && original != primary) add(hash(original), packed)
                                }
                            }
                        }
                    }
                }
            }
        } catch (e: java.io.IOException) { return "the IMDb title list did not unpack: ${e.message}" }
        if (n < MIN_ROWS) return "the IMDb title list held too few titles ($n)"
        sortPairs(hs, ps, n)
        var m = 0
        for (i in 0 until n) { if (m > 0 && hs[m - 1] == hs[i] && ps[m - 1] == ps[i]) continue; hs[m] = hs[i]; ps[m] = ps[i]; m++ }
        return writeLongs(out, m, 2, hs, ps)
    }

    /** Heap sort of the pairs (h, p) by h then p (two arrays that must move together, with no object for each pair). */
    private fun sortPairs(h: LongArray, p: LongArray, n: Int) {
        fun less(i: Int, j: Int) = h[i] < h[j] || (h[i] == h[j] && p[i] < p[j])
        fun swap(i: Int, j: Int) { val a = h[i]; h[i] = h[j]; h[j] = a; val b = p[i]; p[i] = p[j]; p[j] = b }
        fun down(start: Int, end: Int) {
            var root = start
            while (true) {
                var child = root * 2 + 1; if (child >= end) return
                if (child + 1 < end && less(child, child + 1)) child++
                if (!less(root, child)) return
                swap(root, child); root = child
            }
        }
        for (s in (n - 2) / 2 downTo 0) down(s, n)
        for (end in n - 1 downTo 1) { swap(0, end); down(0, end) }
    }

    fun have(f: File) = f.length() >= 8
    fun count(f: File) = f.length() / 8
    fun haveTitles(f: File) = f.length() >= 16
    fun countTitles(f: File) = f.length() / 16

    /** The rating (0.0 to 10.0) of "tt0111161", or null. Looked up on disk by a binary search. */
    fun rating(f: File, tt: String): Double? {
        val id = ttNumber(tt); if (id == 0L || !have(f)) return null
        try {
            RandomAccessFile(f, "r").use { r ->
                var lo = 0L; var hi = r.length() / 8 - 1; val b = ByteArray(8)
                while (lo <= hi) {
                    val mid = (lo + hi) / 2
                    r.seek(mid * 8); r.readFully(b)
                    var v = 0L; for (k in 0 until 8) v = v or ((b[k].toLong() and 0xFF) shl (8 * k))
                    val got = v ushr 16
                    if (got == id) return (v and 0xFFFF) / 10.0
                    if (got < id) lo = mid + 1 else hi = mid - 1
                }
            }
        } catch (_: java.io.IOException) {}
        return null
    }

    /** Passes a download through and tells [note] how far it has got (a percent when the size is known, else megabytes). */
    class Counting(private val inp: InputStream, private val total: Long, private val note: (String) -> Unit) : InputStream() {
        private var got = 0L; private var shown = -1
        private fun tick(n: Int) {
            got += n
            val s = if (total > 0) (got * 100 / total).toInt() else (got shr 20).toInt()
            if (s != shown) { shown = s; note(if (total > 0) "Loading IMDb names... $s%" else "Loading IMDb names... $s MB") }
        }
        override fun read(): Int { val b = inp.read(); if (b >= 0) tick(1); return b }
        override fun read(b: ByteArray, off: Int, len: Int): Int { val n = inp.read(b, off, len); if (n > 0) tick(n); return n }
        override fun close() = inp.close()
    }

    /** The name file, open for lookups (close it when done). */
    class Titles(private val f: File, private val ratings: File) : AutoCloseable {
        private val r: RandomAccessFile? = try { if (haveTitles(f)) RandomAccessFile(f, "r") else null } catch (_: java.io.IOException) { null }
        val usable get() = r != null
        override fun close() { try { r?.close() } catch (_: java.io.IOException) {} }

        /** Every title that goes by this name (its own or its original one), one entry per title, up to 64. */
        fun named(title: String): List<Info> {
            val f = r ?: return emptyList()
            val l = loose(title); if (l.isEmpty()) return emptyList()
            val want = hash(l); val out = ArrayList<Info>()
            try {
                var lo = 0L; var hi = f.length() / 16; val b = ByteArray(16)
                while (lo < hi) {
                    val mid = (lo + hi) / 2
                    f.seek(mid * 16); f.readFully(b)
                    if (long(b, 0) < want) lo = mid + 1 else hi = mid
                }
                f.seek(lo * 16)
                var i = lo; val n = f.length() / 16
                while (i < n && out.size < 64) {
                    f.readFully(b)
                    if (long(b, 0) != want) break
                    val t = unpack(long(b, 8))
                    if (out.none { it.id == t.id }) out.add(t)
                    i++
                }
            } catch (_: java.io.IOException) {}
            return out
        }
        private fun long(b: ByteArray, at: Int): Long { var v = 0L; for (k in 0 until 8) v = v or ((b[at + k].toLong() and 0xFF) shl (8 * k)); return v }

        /**
         * "tt0111161" for the film (or show) the provider calls [title], or "" when it is not clear which one it is: the name has to be the
         * same, a known year has to be that year or one either side, a provider rating near IMDb's counts for the title, and when two
         * titles are left that look equally likely (and neither has twice the votes) the answer is "" - a blank is better than somebody
         * else's rating.
         */
        fun match(show: Boolean, title: String, year: Int?, providerRating: Double): String {
            for (v in variants(title)) { val tt = matchOne(show, v, year, providerRating); if (tt.isNotEmpty()) return tt }
            return ""
        }
        private fun matchOne(show: Boolean, title: String, year: Int?, providerRating: Double): String {
            class C(val t: Info, val score: Double)
            val ok = ArrayList<C>()
            for (t in named(title)) {
                if (t.show != show || t.votes < MIN_VOTES) continue
                var score = 0.0
                if (year != null && year != 0) {
                    if (t.year == 0) continue
                    val d = Math.abs(t.year - year)
                    if (d > 1) continue                                  // the wrong year
                    if (d == 0) score += 2
                }
                if (providerRating > 0) {
                    val x = rating(ratings, ttString(t.id))
                    if (x != null && Math.abs(x - providerRating) <= 0.7) score += 1     // providers copy these
                }
                ok.add(C(t, score))
            }
            if (ok.isEmpty()) return ""
            ok.sortWith(compareByDescending<C> { it.score }.thenByDescending { it.t.votes })
            if (ok.size > 1 && ok[0].score == ok[1].score && ok[0].t.votes < 2 * ok[1].t.votes) return ""      // a coin flip
            return ttString(ok[0].t.id)
        }
    }

    // ---- what TMDB said for titles the list could not place, kept so each is asked only once: "key<TAB>tt0111161" (or "-" for
    // "TMDB could not tell either") a line. Lines are only added; a new IMDb file forgets the "-" ones.
    fun loadSaved(f: File): HashMap<String, String> {
        val m = HashMap<String, String>()
        try { if (f.exists()) f.forEachLine { line -> val t = line.indexOf('\t'); if (t > 0) { val v = line.substring(t + 1); if (v == "-" || ttNumber(v) != 0L) m[line.substring(0, t)] = v } } }
        catch (_: java.io.IOException) {}
        return m
    }
    fun appendSaved(f: File, key: String, tt: String) {
        if (key.isEmpty() || '\t' in key || '\n' in key) return
        try { f.appendText(key + "\t" + (tt.ifEmpty { "-" }) + "\n") } catch (_: java.io.IOException) {}
    }
    fun forgetMisses(f: File) {
        val m = loadSaved(f); if (m.isEmpty() && !f.exists()) return
        try {
            val tmp = File(f.parentFile, f.name + ".tmp")
            tmp.bufferedWriter().use { w -> for ((k, v) in m) if (v != "-") w.write(k + "\t" + v + "\n") }
            if (!tmp.renameTo(f)) { f.delete(); tmp.renameTo(f) }
        } catch (_: java.io.IOException) {}
    }
}
