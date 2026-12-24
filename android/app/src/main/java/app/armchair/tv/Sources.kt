package app.armchair.tv

import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.OkHttpClient
import okhttp3.Request
import org.json.JSONArray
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

    fun live(server: String, user: String, pass: String): Playlist {
        val base = server.trim().trimEnd('/')
        fun api(action: String) = "$base/player_api.php?username=$user&password=$pass&action=$action"
        val cats = HashMap<String, String>()
        val ca = JSONArray(Http.get(api("get_live_categories")))
        for (i in 0 until ca.length()) {
            val o = ca.getJSONObject(i)
            cats[o.optString("category_id")] = o.optString("category_name")
        }
        val sa = JSONArray(Http.get(api("get_live_streams")))
        val out = ArrayList<Channel>(sa.length())
        for (i in 0 until sa.length()) {
            val o = sa.getJSONObject(i)
            val id = o.optString("stream_id")
            out += Channel(
                id = id,
                name = o.optString("name"),
                group = cats[o.optString("category_id")] ?: "Other",
                logo = o.optString("stream_icon").ifBlank { null },
                url = "$base/live/$user/$pass/$id.m3u8",
                epgId = o.optString("epg_channel_id").ifBlank { null },
                streamId = id,
                num = o.optInt("num"),
                archiveDays = if (o.optInt("tv_archive") == 1) o.optInt("tv_archive_duration").let { if (it > 0) it else 3 } else 0,
            )
        }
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
