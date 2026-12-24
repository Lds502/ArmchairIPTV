package app.armchair.tv

import android.content.Context
import android.util.Xml
import org.xmlpull.v1.XmlPullParser
import java.io.BufferedInputStream
import java.io.File
import java.io.FileInputStream
import java.io.InputStream
import java.util.GregorianCalendar
import java.util.TimeZone
import java.util.concurrent.TimeUnit
import java.util.zip.GZIPInputStream

fun normalizeName(s: String?): String = (s ?: "").lowercase().filter { it.isLetterOrDigit() }

/** Schedules by XMLTV channel id, with a name fallback like the desktop app. */
class EpgIndex(
    private val byId: Map<String, List<Programme>>,
    private val byName: Map<String, String>,
) {
    val channelCount: Int get() = byId.size
    val programmeCount: Int get() = byId.values.sumOf { it.size }
    /** A rough size in bytes for the memory readout: the programme objects (their texts are shared, pooled when read). */
    fun approxBytes(): Long = programmeCount * 56L + byId.size * 140L + byName.size * 100L

    private val memo = java.util.concurrent.ConcurrentHashMap<Pair<String?, String>, List<Programme>>()

    /** A channel's programmes. Remembered by what they are found with (a refresh can change it under the same channel id): finding them lower-cases and re-spells the names, and the lists ask for every row on every redraw. */
    fun list(ch: Channel): List<Programme> = memo.getOrPut(ch.epgId to ch.name) {
        val id = ch.epgId?.trim()?.lowercase()
        val direct = if (!id.isNullOrEmpty()) byId[id] else null
        direct ?: byName[normalizeName(ch.name)]?.let { byId[it] } ?: emptyList()
    }

    fun now(ch: Channel, t: Long): Programme? = list(ch).firstOrNull { it.start <= t && t < it.stop }

    /** Programmes whose title contains [q] and that have not finished, soonest first; one per channel. Safe off the main thread; [alive] is asked now and then. */
    fun search(q: String, chans: List<Channel>, t: Long, limit: Int = 40, alive: () -> Boolean = { true }): List<Pair<Channel, Programme>> {
        val n = q.trim()
        if (n.length < 2) return emptyList()
        val out = ArrayList<Pair<Channel, Programme>>()
        // Channels that share a schedule (HD / SD / regional copies) share the answer; the match makes no lower-cased copy of any title.
        val seen = java.util.IdentityHashMap<List<Programme>, Programme?>()
        var i = 0
        for (c in chans) {
            if ((++i and 255) == 0 && !alive()) return emptyList()
            if (c.vod) continue
            val l = list(c)
            if (l.isEmpty()) continue
            val p = if (seen.containsKey(l)) seen[l] else { val f = l.firstOrNull { it.stop > t && it.title.contains(n, ignoreCase = true) }; seen[l] = f; f }
            if (p != null) out += c to p
        }
        return out.sortedBy { it.second.start }.take(limit)
    }

    /** First programme starting at or after [t]. */
    fun after(ch: Channel, t: Long): Programme? = list(ch).firstOrNull { it.start >= t }

    /**
     * The index kept in a compact file, so the next start reads it in a second or two instead of parsing the whole XML again (which takes
     * most of a minute on a small stick). [key] says what it was made from; a file made from something else is not used.
     */
    fun save(f: File, key: String) {
        try {
            val strings = LinkedHashMap<String, Int>()
            fun ix(s: String): Int = strings.getOrPut(s) { strings.size }
            for (l in byId.values) for (p in l) { ix(p.title); ix(p.desc) }
            val tmp = File(f.path + ".tmp")
            java.io.DataOutputStream(java.io.BufferedOutputStream(java.io.FileOutputStream(tmp), 64 * 1024)).use { o ->
                o.writeInt(MAGIC); o.writeUTF(key)
                o.writeInt(strings.size); for (s in strings.keys) o.writeUTF(s)
                o.writeInt(byName.size); for ((k, v) in byName) { o.writeUTF(k); o.writeUTF(v) }
                o.writeInt(byId.size)
                for ((id, l) in byId) {
                    o.writeUTF(id); o.writeInt(l.size)
                    for (p in l) { o.writeLong(p.start); o.writeLong(p.stop); o.writeInt(ix(p.title)); o.writeInt(ix(p.desc)) }
                }
            }
            f.delete(); tmp.renameTo(f)
        } catch (e: Exception) {
            android.util.Log.w("Armchair", "guide: could not save the index (${e.javaClass.simpleName})"); f.delete()
        }
    }

    /** Two guides as one: a channel in both keeps the programmes of both, each start time once. */
    fun merge(o: EpgIndex): EpgIndex {
        val ids = HashMap<String, List<Programme>>(byId)
        for ((id, l) in o.byId) ids[id] = ids[id]?.let { (it + l).sortedBy { p -> p.start }.distinctBy { p -> p.start } } ?: l
        return EpgIndex(ids, byName + o.byName.filterKeys { it !in byName })
    }

    companion object {
        private const val MAGIC = 0x41524D31   // "ARM1"
        /** The index saved by [save], or null if there is none, it is damaged, or it was made from something else than [key]. */
        fun load(f: File, key: String): EpgIndex? {
            if (!f.exists()) return null
            return try {
                java.io.DataInputStream(java.io.BufferedInputStream(java.io.FileInputStream(f), 64 * 1024)).use { i ->
                    if (i.readInt() != MAGIC || i.readUTF() != key) return null
                    val strings = Array(i.readInt()) { i.readUTF() }
                    val names = HashMap<String, String>()
                    repeat(i.readInt()) { names[i.readUTF()] = i.readUTF() }
                    val n = i.readInt()
                    val byId = HashMap<String, List<Programme>>(n * 2)
                    repeat(n) {
                        val id = i.readUTF(); val c = i.readInt()
                        val l = ArrayList<Programme>(c)
                        repeat(c) { val s = i.readLong(); val e = i.readLong(); l.add(Programme(s, e, strings[i.readInt()], strings[i.readInt()])) }
                        byId[id] = l
                    }
                    EpgIndex(byId, names)
                }
            } catch (e: Exception) { null }
        }
    }
}

/** Several guide links typed in one field: a space, comma or new line between them (a comma inside one link stays). */
fun splitGuideUrls(text: String?): List<String> =
    (text ?: "").trim().split(Regex("[\\s,;|]+(?=https?://)")).map { it.trim() }.filter { it.isNotEmpty() }

object Xmltv {
    /** Minutes the guide is moved by (Settings > Guide > Guide times). */
    @Volatile var shiftMs = 0L
    /** Settings > Guide > Past programmes kept: how far back the guide reaches. */
    @Volatile var pastMs = 6 * 3600_000L
    /** Settings > Guide > Keep programme descriptions. */
    @Volatile var keepDesc = true
    /** How far ahead the guide reaches. */
    @Volatile var aheadMs = 36 * 3600_000L
    private val tre = Regex("""(\d{4})(\d{2})(\d{2})(\d{2})(\d{2})(\d{2})?\s*(Z|[+-]\d{4})?""", RegexOption.IGNORE_CASE)

    /** YYYYMMDDHHMMSS [+-ZZZZ]; the offset may follow without a space. No offset means local time. */
    fun time(s: String?): Long? {
        val t = s?.trim() ?: return null
        return quick(t) ?: search(t)
    }

    /** The usual spelling of a date, read digit by digit: a big guide holds hundreds of thousands. Null for any other spelling. */
    private fun quick(t: String): Long? {
        fun num(at: Int, n: Int): Int {
            var v = 0
            for (i in at until at + n) { val d = (t.getOrNull(i) ?: return -1) - '0'; if (d !in 0..9) return -1; v = v * 10 + d }
            return v
        }
        val year = num(0, 4); val month = num(4, 2); val day = num(6, 2); val hour = num(8, 2); val min = num(10, 2); val sec = num(12, 2)
        if (year < 1600 || month !in 1..12 || day < 0 || hour < 0 || min < 0 || sec < 0) return null
        var i = 14
        while (i < t.length && t[i] == ' ') i++
        val off = when (t.getOrNull(i)) {
            'Z', 'z' -> 0
            '+', '-' -> { val h = num(i + 1, 2); val m = num(i + 3, 2); if (h < 0 || m < 0) return null; (h * 60 + m) * (if (t[i] == '-') -1 else 1) }
            null -> return GregorianCalendar().apply { clear(); set(year, month - 1, day, hour, min, sec) }.timeInMillis
            else -> return null
        }
        // days since 1970, with the year starting in March so that the leap day comes last
        val y = if (month > 2) year else year - 1
        val days = y * 365L + y / 4 - y / 100 + y / 400 + (153 * (month + (if (month > 2) -3 else 9)) + 2) / 5 + day - 1 - 719468
        return (((days * 24 + hour) * 60 + min - off) * 60 + sec) * 1000
    }

    private fun search(t: String): Long? {
        val m = tre.find(t) ?: return null
        val g = m.groupValues
        val off = g[7]
        val tz = if (off.isEmpty()) TimeZone.getDefault() else TimeZone.getTimeZone("UTC")
        val cal = GregorianCalendar(tz)
        cal.clear()
        cal.set(g[1].toInt(), g[2].toInt() - 1, g[3].toInt(), g[4].toInt(), g[5].toInt(), g[6].ifEmpty { "0" }.toInt())
        var ms = cal.timeInMillis
        if (off.length == 5) {
            val sign = if (off[0] == '-') -1 else 1
            ms -= sign * (off.substring(1, 3).toInt() * 60 + off.substring(3, 5).toInt()) * 60_000L
        }
        return ms
    }

    fun parse(input: InputStream, channels: List<Channel>, from: Long, to: Long): EpgIndex =
        parse(Xml.newPullParser().apply { setInput(input, null) }, channels, from, to)

    fun parse(p: XmlPullParser, channels: List<Channel>, from: Long, to: Long): EpgIndex {
        val wantedIds = HashSet<String>()
        val wantedNames = HashSet<String>()
        for (c in channels) {
            c.epgId?.trim()?.lowercase()?.takeIf { it.isNotEmpty() }?.let { wantedIds += it }
            normalizeName(c.name).takeIf { it.isNotEmpty() }?.let { wantedNames += it }
        }
        val nameToId = HashMap<String, String>()
        val matched = HashSet<String>()
        val rows = HashMap<String, ArrayList<Programme>>()
        val pool = HashMap<String, String>()
        fun pooled(s: String): String = pool.getOrPut(s) { s }

        try {
            var ev = p.eventType
            while (ev != XmlPullParser.END_DOCUMENT) {
                if (ev == XmlPullParser.START_TAG) {
                    when (p.name) {
                        "channel" -> {
                            val id = p.getAttributeValue(null, "id")?.trim()?.lowercase().orEmpty()
                            while (true) {
                                ev = p.next()
                                if (ev == XmlPullParser.END_DOCUMENT || (ev == XmlPullParser.END_TAG && p.name == "channel")) break
                                if (ev == XmlPullParser.START_TAG && p.name == "display-name") {
                                    val n = normalizeName(p.nextText())
                                    if (id.isNotEmpty() && n in wantedNames && id !in wantedIds) {
                                        nameToId.putIfAbsent(n, id); matched += id
                                    }
                                }
                            }
                        }
                        "programme" -> {
                            val cid = p.getAttributeValue(null, "channel")?.trim()?.lowercase().orEmpty()
                            // most of a guide is for other channels or other days: only what is kept has its texts read
                            if (cid in wantedIds || cid in matched) {
                                val start = Xmltv.time(p.getAttributeValue(null, "start"))?.plus(Xmltv.shiftMs)
                                val stop = Xmltv.time(p.getAttributeValue(null, "stop"))?.plus(Xmltv.shiftMs)
                                if (start != null && stop != null && stop > from && start < to) {
                                    var title = ""; var desc = ""
                                    while (true) {
                                        ev = p.next()
                                        if (ev == XmlPullParser.END_DOCUMENT || (ev == XmlPullParser.END_TAG && p.name == "programme")) break
                                        if (ev == XmlPullParser.START_TAG) when (p.name) {
                                            "title" -> if (title.isEmpty()) title = p.nextText().trim()
                                            "desc" -> if (Xmltv.keepDesc && desc.isEmpty()) desc = p.nextText().trim().take(280)   // long blurbs cost memory on a small stick
                                        }
                                    }
                                    rows.getOrPut(cid) { ArrayList() }.add(Programme(start, stop, pooled(title), pooled(desc)))
                                }
                            }
                        }
                    }
                }
                ev = p.next()
            }
        } catch (e: Exception) {
            // A cut-off download still gives what was read so far.
            if (rows.isEmpty()) throw e
        }
        val byId = HashMap<String, List<Programme>>(rows.size)
        for ((id, list) in rows) byId[id] = list.sortedBy { it.start }.distinctBy { it.start }
        return EpgIndex(byId, nameToId)
    }
}

object EpgLoader {
    /** Where the downloaded guides are kept. Not the cache folder: Android empties that whenever storage runs low, which on a small stick is often, and the guide then had to be fetched again. */
    private fun dir(ctx: Context): File = File(ctx.filesDir, "guide").also { it.mkdirs() }
    /** Is a download due: any of the links has no saved guide, or one older than [maxAgeMs]? */
    fun due(ctx: Context, url: String, maxAgeMs: Long): Boolean {
        val urls = splitGuideUrls(url).ifEmpty { listOf(url) }
        val now = System.currentTimeMillis()
        return urls.any { u -> File(dir(ctx), "epg-${u.hashCode()}.xml").let { !it.exists() || now - it.lastModified() > maxAgeMs } }
    }
    /** Is there a saved index (so the guide will load in about a second)? */
    fun hasSavedIndex(ctx: Context): Boolean = dir(ctx).listFiles()?.any { it.name.endsWith(".idx") } == true
    fun clearCache(ctx: Context) {
        ctx.cacheDir.listFiles()?.forEach { if (it.name.startsWith("epg-")) it.delete() }   // copies saved by earlier versions
        dir(ctx).listFiles()?.forEach { it.delete() }
    }
    /** The guide of one link, or the guides of several joined into one: a link that fails is left out, all failing is a failure. */
    fun load(ctx: Context, url: String, channels: List<Channel>, force: Boolean = false, maxAgeMs: Long = 6 * 3600_000L): EpgIndex {
        val urls = splitGuideUrls(url).ifEmpty { listOf(url) }
        if (urls.size == 1) return loadOne(ctx, urls[0], channels, force, maxAgeMs)
        var out: EpgIndex? = null; var last: Exception? = null
        for (u in urls) {
            try { val one = loadOne(ctx, u, channels, force, maxAgeMs); out = out?.merge(one) ?: one } catch (e: Exception) { last = e }
        }
        return out ?: throw (last ?: IllegalStateException("none of the guide links answered"))
    }

    private fun loadOne(ctx: Context, url: String, channels: List<Channel>, force: Boolean, maxAgeMs: Long): EpgIndex {
        val f = File(dir(ctx), "epg-${url.hashCode()}.xml")
        // a copy saved by an earlier version, in the cache folder, is moved here rather than fetched again
        val old = File(ctx.cacheDir, "epg-${url.hashCode()}.xml")
        if (!f.exists() && old.exists()) { try { old.copyTo(f, overwrite = true); f.setLastModified(old.lastModified()); old.delete() } catch (_: Exception) {} }
        val age = System.currentTimeMillis() - f.lastModified()
        val stale = force || !f.exists() || age > maxAgeMs
        if (stale) {
            try { download(url, f) } catch (e: Exception) { if (!f.exists()) throw e }
        }
        // what the index is made from: the downloaded file, the guide settings, and which channels it was matched to
        var sig = channels.size.toLong()
        for (c in channels) sig = sig * 31 + (c.epgId?.hashCode() ?: 0) * 17L + c.name.hashCode()
        val key = "${f.length()}|${f.lastModified()}|${Xmltv.shiftMs}|${Xmltv.pastMs}|${Xmltv.aheadMs}|${Xmltv.keepDesc}|$sig"
        val idxFile = File(f.path.removeSuffix(".xml") + ".idx")
        EpgIndex.load(idxFile, key)?.let { return it }
        val now = System.currentTimeMillis()
        val raw = BufferedInputStream(FileInputStream(f), 64 * 1024)
        raw.mark(2)
        val b1 = raw.read(); val b2 = raw.read()
        raw.reset()
        val stream = if (b1 == 0x1f && b2 == 0x8b) GZIPInputStream(raw, 64 * 1024) else raw
        val idx = stream.use { Xmltv.parse(it, channels, now - Xmltv.pastMs, now + Xmltv.aheadMs) }
        idx.save(idxFile, key)
        return idx
    }

    /** Does this link answer with an XMLTV guide? Reads only the start of it (gzip is unpacked). Returns (ok, what was found). */
    fun check(url: String): Pair<Boolean, String> {
        return try {
            val (clean, basic) = splitAuth(url)
            val req = okhttp3.Request.Builder().url(clean).header("User-Agent", Http.userAgent).apply { basic?.let { header("Authorization", it) } }.build()
            Http.client.newBuilder().readTimeout(20, TimeUnit.SECONDS).build().newCall(req).execute().use { r ->
                if (!r.isSuccessful) return false to "HTTP ${r.code}"
                val raw = r.body?.byteStream() ?: return false to "empty"
                val buf = java.io.BufferedInputStream(raw)
                buf.mark(4)
                val gz = buf.read() == 0x1f && buf.read() == 0x8b
                buf.reset()
                val src = if (gz) try { java.util.zip.GZIPInputStream(buf) } catch (_: Exception) { return false to "damaged gzip" } else buf
                val bytes = ByteArray(64 * 1024)
                var n = 0
                try { while (n < bytes.size) { val k = src.read(bytes, n, bytes.size - n); if (k < 0) break; n += k } } catch (_: Exception) { if (n == 0) return false to "damaged gzip" }
                if (n == 0) return false to "empty"
                val low = String(bytes, 0, n, Charsets.ISO_8859_1).lowercase()
                when {
                    "<tv" in low || "<channel" in low || "<programme" in low -> true to ("a guide" + if (gz) " (gzip)" else "")
                    "<html" in low.take(2000) -> false to "a web page, not a guide"
                    else -> false to "not an XMLTV guide"
                }
            }
        } catch (e: Exception) { false to "no answer (${e.javaClass.simpleName})" }
    }

    private fun download(url: String, dest: File) {
        val client = Http.client.newBuilder().readTimeout(180, TimeUnit.SECONDS).build()
        val (clean, basic) = splitAuth(url)
        val req = okhttp3.Request.Builder().url(clean).header("User-Agent", Http.userAgent).apply { basic?.let { header("Authorization", it) } }.build()
        val tmp = File(dest.path + ".part")
        client.newCall(req).execute().use { r ->
            if (!r.isSuccessful) error("Guide: HTTP ${r.code}")
            val body = r.body ?: error("Guide: empty response")
            body.byteStream().use { i -> tmp.outputStream().use { o -> i.copyTo(o) } }
        }
        if (!tmp.renameTo(dest)) { dest.delete(); tmp.renameTo(dest) }
    }
}
