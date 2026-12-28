package app.armchair.tv

/**
 * The whole movie or show list, kept small. What a result row shows (id, name, picture, rating, year, file type) is packed into one block of bytes,
 * and every name in lower case sits in one string for searching. A [VodItem] is only made for the few rows that are looked at.
 * (About a fifth of the memory of one object per title.)
 */
class VodCompact(
    val kind: String,
    val at: Long,
    private val offs: IntArray,      // size+1 byte positions in [data]
    private val data: ByteArray,     // the records, one after another: id, name, picture, rating, year, ext, separated by SEP
    private val loffs: IntArray,     // size+1 character positions in [lower]
    private val lower: String,       // every name in lower case, each followed by a new line
) {
    val size: Int get() = offs.size - 1
    /** A rough size for the memory readout. */
    val approxBytes: Long get() = data.size + (offs.size + loffs.size) * 4L + lower.length * 2L

    /** The six fields of title [i]: id, name, picture, rating, year, ext. */
    fun fields(i: Int): List<String> {
        val s = String(data, offs[i], offs[i + 1] - offs[i], Charsets.UTF_8)
        val f = ArrayList<String>(6)
        var p = 0
        while (f.size < 5) {
            val q = s.indexOf(SEP, p)
            if (q < 0) break
            f.add(s.substring(p, q)); p = q + 1
        }
        f.add(s.substring(minOf(p, s.length)))
        while (f.size < 6) f.add("")
        return f
    }
    fun item(i: Int): VodItem {
        val f = fields(i)
        return VodItem(id = f[0], kind = kind, name = f[1], icon = f[2], rating = f[3], year = f[4], ext = f[5])
    }
    private fun lowerName(i: Int): String = lower.substring(loffs[i], loffs[i + 1] - 1)
    /** The title whose name holds character [p] of [lower]. */
    private fun recordAt(p: Int): Int {
        var lo = 0; var hi = size - 1
        while (lo < hi) {
            val mid = (lo + hi + 1) ushr 1
            if (loffs[mid] <= p) lo = mid else hi = mid - 1
        }
        return lo
    }

    /** Titles whose name holds every word; names that start with [first] lead, then alphabetical. Only the [limit] shown are made into items. */
    fun search(words: List<String>, first: String, limit: Int): List<VodItem> {
        if (size == 0 || words.isEmpty()) return emptyList()
        val key = words.maxByOrNull { it.length } ?: return emptyList()      // the longest word is the rarest: look for it first
        val hits = ArrayList<Int>()
        var p = lower.indexOf(key)
        while (p >= 0) {
            val r = recordAt(p)
            val s = loffs[r]; val e = loffs[r + 1] - 1
            var ok = true
            for (w in words) {
                if (w === key) continue
                val j = lower.indexOf(w, s)
                if (j < 0 || j + w.length > e) { ok = false; break }
            }
            if (ok) hits.add(r)
            p = lower.indexOf(key, loffs[r + 1])
        }
        if (hits.isEmpty()) return emptyList()
        val named = hits.map { lowerName(it) to it }
        return named.sortedWith(compareBy({ !it.first.startsWith(first) }, { it.first })).take(limit).map { item(it.second) }
    }

    fun writeTo(o: java.io.DataOutputStream) {
        o.writeLong(at); o.writeInt(size)
        for (x in offs) o.writeInt(x)
        for (x in loffs) o.writeInt(x)
        o.writeInt(data.size); o.write(data)
        val lb = lower.toByteArray(Charsets.UTF_8)
        o.writeInt(lb.size); o.write(lb)
    }

    /** Builds the packed list one title at a time. */
    class Builder(private val kind: String, hint: Int) {
        private var offs = IntArray(hint + 1)
        private var loffs = IntArray(hint + 1)
        private var n = 0
        private val data = java.io.ByteArrayOutputStream(maxOf(1024, hint * 150))
        private val lower = StringBuilder(maxOf(64, hint * 28))
        private fun clean(s: String) = if (s.indexOf(SEP) >= 0 || s.indexOf('\n') >= 0) s.replace(SEP, ' ').replace('\n', ' ') else s
        fun add(id: String, name: String, icon: String, rating: String, year: String, ext: String) {
            if (n + 1 >= offs.size) { offs = offs.copyOf(offs.size * 2); loffs = loffs.copyOf(loffs.size * 2) }
            offs[n] = data.size(); loffs[n] = lower.length
            val nm = clean(name)
            data.write((clean(id) + SEP + nm + SEP + clean(icon) + SEP + clean(rating) + SEP + clean(year) + SEP + clean(ext)).toByteArray(Charsets.UTF_8))
            lower.append(nm.lowercase()).append('\n')
            n++
        }
        fun build(at: Long): VodCompact {
            offs[n] = data.size(); loffs[n] = lower.length
            return VodCompact(kind, at, offs.copyOf(n + 1), data.toByteArray(), loffs.copyOf(n + 1), lower.toString())
        }
    }

    companion object {
        const val SEP = '\u0001'
        /** How many titles a saved list holds, from the start of its file (the same in both forms of it); null when it was made from something else than [key]. */
        fun savedSize(i: java.io.DataInputStream, key: String): Int? {
            val magic = i.readInt()
            if ((magic != 0x564F4431 && magic != 0x564F4432) || i.readUTF() != key) return null
            i.readLong()
            return i.readInt().takeIf { it in 0..2_000_000 }
        }
        fun readFrom(i: java.io.DataInputStream, kind: String): VodCompact? {
            val at = i.readLong(); val n = i.readInt()
            if (n < 0 || n > 2_000_000) return null
            val offs = IntArray(n + 1); for (x in 0..n) offs[x] = i.readInt()
            val loffs = IntArray(n + 1); for (x in 0..n) loffs[x] = i.readInt()
            val dl = i.readInt()
            if (dl < 0 || dl > 300_000_000 || offs[n] != dl) return null
            val data = ByteArray(dl); i.readFully(data)
            val ll = i.readInt()
            if (ll < 0 || ll > 100_000_000) return null
            val lb = ByteArray(ll); i.readFully(lb)
            val lower = String(lb, Charsets.UTF_8)
            if (loffs[n] != lower.length) return null
            return VodCompact(kind, at, offs, data, loffs, lower)
        }
    }
}

/**
 * A list of titles read straight from a [VodCompact], so nothing is copied: the screens ask for row after row and each is made when asked.
 * [order] is a different order (sorted by rating, say) as positions in the packed list.
 */
class VodView(private val c: VodCompact, private val order: IntArray? = null) : kotlin.collections.AbstractList<VodItem>(), java.util.RandomAccess {
    override val size: Int get() = order?.size ?: c.size
    override fun get(index: Int): VodItem = c.item(order?.get(index) ?: index)
    // the same list is the same list: comparing the rows one by one (tens of thousands) would only slow the screen down
    override fun equals(other: Any?) = this === other
    override fun hashCode() = System.identityHashCode(this)

    private fun real(i: Int) = order?.get(i) ?: i
    /** The same titles, best [key] first (a title with no value should give a negative number, so it comes last). */
    fun sortedByKey(key: (VodItem) -> Double): VodView {
        val n = size
        val k = DoubleArray(n) { key(get(it)) }
        val sorted = (0 until n).sortedByDescending { k[it] }
        return VodView(c, IntArray(n) { real(sorted[it]) })
    }
    /** The same titles in another order; [tidy] is how a name is shown (prefixes removed). */
    fun sorted(mode: String, tidy: (String) -> String): VodView {
        val n = size
        val idx = (0 until n).toList()
        val sorted: List<Int> = when (mode) {
            "rating" -> { val k = DoubleArray(n) { c.fields(real(it))[3].toDoubleOrNull() ?: -1.0 }; idx.sortedByDescending { k[it] } }
            "year" -> { val k = DoubleArray(n) { c.fields(real(it))[4].toDoubleOrNull() ?: -1.0 }; idx.sortedByDescending { k[it] } }
            "name" -> { val k = Array(n) { tidy(c.fields(real(it))[1]).lowercase() }; idx.sortedBy { k[it] } }
            else -> return this
        }
        return VodView(c, IntArray(n) { real(sorted[it]) })
    }
}
