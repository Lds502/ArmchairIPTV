package app.armchair.tv

import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.OkHttpClient
import okhttp3.Request
import java.util.concurrent.TimeUnit

object Http {
    val client: OkHttpClient = OkHttpClient.Builder()
        .connectTimeout(15, TimeUnit.SECONDS)
        .readTimeout(60, TimeUnit.SECONDS)
        .build()

    /** What "Identify as" sends; set from the settings. */
    @Volatile var userAgent = "ArmchairTV/0.1"

    fun get(url: String, auth: String? = null): String {
        val (clean, basic) = splitAuth(url)
        val req = Request.Builder().url(clean).header("User-Agent", userAgent).apply { (auth ?: basic)?.let { header("Authorization", it) } }.build()
        client.newCall(req).execute().use { r ->
            if (!r.isSuccessful) error("HTTP ${r.code} from ${url.toHttpUrl().host}")
            return r.body?.string() ?: ""
        }
    }

    /** The response as text, a piece at a time. */
    fun <T> text(url: String, read: (java.io.Reader) -> T): T {
        val (clean, basic) = splitAuth(url)
        val req = Request.Builder().url(clean).header("User-Agent", userAgent).apply { basic?.let { header("Authorization", it) } }.build()
        client.newCall(req).execute().use { r ->
            if (!r.isSuccessful) error("HTTP ${r.code} from ${url.toHttpUrl().host}")
            return read(r.body?.charStream() ?: "".reader())
        }
    }

    /** Reads the response as a stream, so a very large list is never held as one string. */
    fun open(url: String, auth: String? = null, read: (java.io.InputStream) -> Unit) {
        val (clean, basic) = splitAuth(url)
        val req = Request.Builder().url(clean).header("User-Agent", userAgent).apply { (auth ?: basic)?.let { header("Authorization", it) } }.build()
        client.newCall(req).execute().use { r ->
            if (!r.isSuccessful) error("HTTP ${r.code} from ${url.toHttpUrl().host}")
            r.body?.byteStream()?.let(read)
        }
    }
}

/** Xtream Codes player_api live channels. */
object Xtream {
    /** Catch-up addresses in the order the desktop app tries them: .ts, .m3u8, then timeshift.php. */
    fun timeshiftUrls(server: String, user: String, pass: String, streamId: String, startMs: Long, minutes: Int,
                      serverOffsetSec: Long? = null, guideShiftMs: Long = 0L): List<String> {
        val base = server.trim().trimEnd('/')
        fun stamp(ms: Long, utc: Boolean): String {
            val f = java.text.SimpleDateFormat("yyyy-MM-dd:HH-mm", java.util.Locale.US)
            if (utc) f.timeZone = java.util.TimeZone.getTimeZone("UTC")
            return f.format(java.util.Date(ms))
        }
        val local = stamp(startMs, false); val utc = stamp(startMs, true)
        val root = "$base/timeshift/$user/$pass/$minutes"
        fun php(s: String) = "$base/streaming/timeshift.php?username=$user&password=$pass&stream=$streamId&start=$s&duration=$minutes"
        // The archive is stamped in the provider's own clock. When it says what that is, that comes first; when it does not, the guide
        // shift (Settings > Guide > Guide times) is put back, because the guide on screen is the provider's times corrected by it.
        val first = when {
            serverOffsetSec != null -> stamp(startMs + serverOffsetSec * 1000L, true)
            guideShiftMs != 0L -> stamp(startMs - guideShiftMs, false)
            else -> null
        }
        val out = arrayListOf<String>()
        if (first != null) { out += "$root/$first/$streamId.ts"; out += "$root/$first/$streamId.m3u8" }
        for (s in listOf(local, utc).distinct()) { out += "$root/$s/$streamId.ts"; out += "$root/$s/$streamId.m3u8" }
        if (first != null) out += php(first)
        for (s in listOf(local, utc).distinct()) out += php(s)
        return out.distinct()
    }

    private val ROW = setOf("stream_id", "name", "category_id", "stream_icon", "epg_channel_id", "num", "tv_archive", "tv_archive_duration")

    /** Hands each object of a JSON list to [row] as it arrives, with only the fields named in [keys], so the list is never held whole. The map is used again for the next one. */
    private fun rows(url: String, keys: Set<String>, row: (Map<String, String>) -> Unit) = Http.text(url) { t ->
        val r = android.util.JsonReader(t)
        r.isLenient = true
        val o = HashMap<String, String>()
        r.beginArray()
        while (r.hasNext()) {
            if (r.peek() != android.util.JsonToken.BEGIN_OBJECT) { r.skipValue(); continue }
            o.clear()
            r.beginObject()
            while (r.hasNext()) { val k = r.nextName(); if (k in keys) o[k] = Vod.scalar(r) else r.skipValue() }
            r.endObject()
            row(o)
        }
    }

    /** One row of get_live_streams; providers send the numbers as numbers or as text. */
    fun channel(o: Map<String, String>, cats: Map<String, String>, root: String): Channel {
        fun int(k: String) = o[k]?.trim()?.toDoubleOrNull()?.toInt() ?: 0
        val id = o["stream_id"].orEmpty()
        return Channel(
            id = id,
            name = o["name"].orEmpty(),
            group = cats[o["category_id"].orEmpty()] ?: "Other",
            logo = o["stream_icon"]?.ifBlank { null },
            url = "$root/$id.m3u8",
            epgId = o["epg_channel_id"]?.ifBlank { null },
            streamId = id,
            num = int("num"),
            archiveDays = if (int("tv_archive") == 1) int("tv_archive_duration").let { if (it > 0) it else 3 } else 0,
        )
    }

    fun live(server: String, user: String, pass: String): Playlist {
        val base = server.trim().trimEnd('/')
        fun api(action: String) = "$base/player_api.php?username=$user&password=$pass&action=$action"
        val cats = HashMap<String, String>()
        rows(api("get_live_categories"), setOf("category_id", "category_name")) { cats[it["category_id"].orEmpty()] = it["category_name"].orEmpty() }
        val out = ArrayList<Channel>()
        rows(api("get_live_streams"), ROW) { out += channel(it, cats, "$base/live/$user/$pass") }
        // (channel numbers are rebased per category when the list is applied: see AppModel.rebaseNums)
        return Playlist(out, "$base/xmltv.php?username=$user&password=$pass")
    }
}

/** Ids for the channels of one list that has none of its own: the address, so a refresh leaves a channel its id wherever it moves to; an address listed again gets a number after it. */
class UrlIds {
    private val used = HashSet<String>()
    private val times = HashMap<String, Int>()
    fun next(url: String): String {
        var id = url
        while (!used.add(id)) { val n = (times[url] ?: 1) + 1; times[url] = n; id = "$url#$n" }
        return id
    }
}

/** Plain M3U / M3U8 playlist. */
object M3u {
    private val attr = Regex("""([\w-]+)="([^"]*)"""")

    fun parse(lines: Sequence<String>): Playlist {
        val out = ArrayList<Channel>()
        val ids = UrlIds()
        var epgUrl: String? = null
        var name = ""; var group = "Other"; var logo: String? = null; var epg: String? = null; var chno: Int? = null
        var pending = false
        for (raw in lines) {
            val line = raw.trim()
            if (line.startsWith("#EXTM3U")) {
                val a = attr.findAll(line).associate { it.groupValues[1].lowercase() to it.groupValues[2] }
                epgUrl = (a["url-tvg"] ?: a["x-tvg-url"])?.split(Regex("[\\s,;|]+(?=https?://)"))?.firstOrNull()?.trim()?.ifBlank { null }
            } else if (line.startsWith("#EXTINF")) {
                val attrs = attr.findAll(line).associate { it.groupValues[1].lowercase() to it.groupValues[2] }
                name = line.substringAfterLast(',').trim().ifEmpty { attrs["tvg-name"] ?: "" }
                group = attrs["group-title"]?.ifBlank { null } ?: "Other"
                logo = attrs["tvg-logo"]?.ifBlank { null }
                epg = attrs["tvg-id"]?.ifBlank { null }
                chno = attrs["tvg-chno"]?.trim()?.toIntOrNull()
                pending = true
            } else if (pending && line.isNotEmpty() && !line.startsWith("#")) {
                out += Channel(id = ids.next(line), name = name, group = group, logo = logo, url = line, epgId = epg, num = chno ?: (out.size + 1))
                pending = false
            }
        }
        return Playlist(out, epgUrl)
    }

    fun load(url: String): Playlist = Http.text(url) { r -> parse(r.buffered().lineSequence()) }
}

/** A link with a login in it (http://user:pass@host/...) as the link without it plus a Basic authorization header value, or the link and null. */
fun splitAuth(url: String): Pair<String, String?> {
    val u = url.toHttpUrlOrNull() ?: return url to null
    if (u.username.isEmpty() && u.password.isEmpty()) return url to null
    val basic = "Basic " + android.util.Base64.encodeToString("${u.username}:${u.password}".toByteArray(), android.util.Base64.NO_WRAP)
    return u.newBuilder().username("").password("").build().toString() to basic
}

/** Has [write] fill a new file that then takes the place of [dest]: two writers of one file cannot mix, and a failed one leaves the old file as it was. */
fun replaceFile(dest: java.io.File, write: (java.io.File) -> Unit) {
    // left by a run that was killed
    dest.parentFile?.listFiles { f -> f.name.startsWith(dest.name) && f.name.endsWith(".part") && System.currentTimeMillis() - f.lastModified() > 86_400_000L }?.forEach { it.delete() }
    val tmp = java.io.File.createTempFile(dest.name, ".part", dest.parentFile)
    try {
        write(tmp)
        if (!tmp.renameTo(dest)) { dest.delete(); tmp.renameTo(dest) }
    } finally { tmp.delete() }
}
