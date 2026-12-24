package app.armchair.tv

import org.json.JSONArray
import org.json.JSONObject

data class VodCat(val id: String, val name: String)

data class VodItem(
    val id: String, val kind: String, val name: String, val icon: String,
    val rating: String = "", val year: String = "", val plot: String = "", val cast: String = "",
    val director: String = "", val genre: String = "", val backdrop: String = "", val duration: String = "",
    val ext: String = "", val file: String = "",
    /** The provider's trailer (a YouTube address), "" when it sends none. */
    val trailer: String = "",
    /** The full release date when the provider gives one, where [year] is only the year. */
    val released: String = "", val country: String = "", val age: String = "", val original: String = "", val added: String = "",
    /** What the provider says about the file, one labelled row each: Container, Resolution, Video, Audio, Bitrate, languages. */
    val fileRows: List<Pair<String, String>> = emptyList(),
    /** When the provider added it (seconds since 1970), 0 when it does not say; for "recently added". */
    val addedTs: Long = 0L,
)

data class Episode(
    val id: String, val season: Int, val num: Int, val title: String, val plot: String,
    val icon: String, val big: String, val dur: String, val air: String, val ext: String, val file: String = "",
    /** The provider sent a picture of this episode itself (not just the show's cover). */
    val ownPicture: Boolean = false,
    /** What the provider says about the file, one labelled row each (see [VodItem.fileRows]). */
    val fileRows: List<Pair<String, String>> = emptyList(),
    /** The provider's own title, which is what playing and Continue watching go by; [title] is tidied for the screen. */
    val rawTitle: String = title,
)

object Vod {
    private fun resolution(w: Int, h: Int): String = when {
        h >= 2000 || w >= 3500 -> "4K"
        h >= 1000 || w >= 1800 -> "1080p"
        h >= 680 || w >= 1200 -> "720p"
        h > 0 -> "${h}p"
        else -> "${w} wide"
    }
    private fun vcodec(c: String) = when (c.lowercase()) { "h264", "avc", "avc1" -> "H.264"; "hevc", "h265" -> "H.265"; "mpeg4" -> "MPEG-4"; "vp9" -> "VP9"; "av1" -> "AV1"; else -> c.uppercase() }
    private fun acodec(c: String) = when (c.lowercase()) { "eac3" -> "E-AC3"; "ac3" -> "AC3"; "aac" -> "AAC"; "mp3" -> "MP3"; "dts" -> "DTS"; else -> c.uppercase() }
    private fun layout(n: Int) = when (n) { 1 -> "mono"; 2 -> "stereo"; 6 -> "5.1"; 8 -> "7.1"; 0 -> ""; else -> "$n ch" }
    /** What the provider says about the file: container, picture, sound and bitrate (whatever it sent), e.g. "MKV  •  1080p  •  H.264  •  AC3 5.1  •  4.2 Mbps". */
    fun fileInfo(ext: String, info: JSONObject?): String {
        val parts = ArrayList<String>()
        if (ext.isNotBlank()) parts += ext.uppercase()
        val v = info?.optJSONObject("video")
        if (v != null) {
            val w = v.optInt("width"); val h = v.optInt("height")
            if (w > 0 || h > 0) parts += resolution(w, h)
            v.optString("codec_name").takeIf { it.isNotBlank() }?.let { parts += vcodec(it) }
        }
        val a = info?.optJSONObject("audio")
        if (a != null) {
            val c = a.optString("codec_name").takeIf { it.isNotBlank() }?.let { acodec(it) }.orEmpty()
            val ch = layout(a.optInt("channels"))
            (c + if (ch.isNotEmpty()) " $ch" else "").trim().takeIf { it.isNotEmpty() }?.let { parts += it }
        }
        val kbps = info?.optString("bitrate")?.toDoubleOrNull() ?: 0.0
        if (kbps > 0) parts += if (kbps >= 1000) "%.1f Mbps".format(kbps / 1000) else "${kbps.toInt()} kbps"
        return parts.joinToString("   •   ")
    }


    /** A trailer's address from what a provider calls youtube_trailer: a video id or a whole address; "" when it sent nothing usable. */
    fun trailerUrl(v: String?): String {
        val t = v?.trim().orEmpty()
        if (t.isEmpty() || t == "null") return ""
        if (t.startsWith("http://", true) || t.startsWith("https://", true)) return t
        return if (Regex("[\\w-]{6,20}").matches(t)) "https://www.youtube.com/watch?v=$t" else ""
    }

    private val LANG = mapOf(
        "eng" to "English", "en" to "English", "fre" to "French", "fra" to "French", "fr" to "French", "ger" to "German", "deu" to "German",
        "de" to "German", "spa" to "Spanish", "es" to "Spanish", "ita" to "Italian", "it" to "Italian", "por" to "Portuguese",
        "pt" to "Portuguese", "dut" to "Dutch", "nld" to "Dutch", "nl" to "Dutch", "rus" to "Russian", "ru" to "Russian", "pol" to "Polish",
        "pl" to "Polish", "tur" to "Turkish", "tr" to "Turkish", "ara" to "Arabic", "ar" to "Arabic", "hin" to "Hindi", "hi" to "Hindi",
        "jpn" to "Japanese", "ja" to "Japanese", "kor" to "Korean", "ko" to "Korean", "chi" to "Chinese", "zho" to "Chinese",
        "zh" to "Chinese", "swe" to "Swedish", "sv" to "Swedish", "nor" to "Norwegian", "no" to "Norwegian", "dan" to "Danish",
        "da" to "Danish", "fin" to "Finnish", "fi" to "Finnish", "gre" to "Greek", "ell" to "Greek", "el" to "Greek", "heb" to "Hebrew",
        "he" to "Hebrew", "cze" to "Czech", "ces" to "Czech", "cs" to "Czech", "hun" to "Hungarian", "hu" to "Hungarian",
        "rum" to "Romanian", "ron" to "Romanian", "ro" to "Romanian", "ukr" to "Ukrainian", "uk" to "Ukrainian", "tha" to "Thai",
        "vie" to "Vietnamese", "ind" to "Indonesian", "wel" to "Welsh", "cym" to "Welsh", "gle" to "Irish", "gla" to "Gaelic",
        "tel" to "Telugu", "tam" to "Tamil", "mal" to "Malayalam", "kan" to "Kannada", "ben" to "Bengali", "urd" to "Urdu",
        "pan" to "Punjabi", "mar" to "Marathi", "guj" to "Gujarati", "per" to "Persian", "fas" to "Persian", "tgl" to "Tagalog",
        "fil" to "Filipino", "may" to "Malay", "msa" to "Malay", "bul" to "Bulgarian", "hrv" to "Croatian", "srp" to "Serbian",
        "slo" to "Slovak", "slk" to "Slovak", "slv" to "Slovenian", "lit" to "Lithuanian", "lav" to "Latvian", "est" to "Estonian",
        "cat" to "Catalan", "afr" to "Afrikaans", "ice" to "Icelandic", "isl" to "Icelandic", "alb" to "Albanian", "sqi" to "Albanian",
        "te" to "Telugu", "ta" to "Tamil", "ml" to "Malayalam", "kn" to "Kannada", "bn" to "Bengali", "ur" to "Urdu", "fa" to "Persian",
        "id" to "Indonesian", "ms" to "Malay", "bg" to "Bulgarian", "hr" to "Croatian", "sr" to "Serbian", "sk" to "Slovak",
        "sl" to "Slovenian", "lt" to "Lithuanian", "lv" to "Latvian", "et" to "Estonian", "ca" to "Catalan", "af" to "Afrikaans",
        "th" to "Thai", "vi" to "Vietnamese", "cy" to "Welsh",
    )

    /** Language names out of whatever a provider sent: "eng,fre", ["English"], [{"language":"eng"}], {"tags":{"language":"eng"}}. In the order given, each once; "und" is left out. */
    fun languages(value: Any?): List<String> {
        val out = ArrayList<String>()
        fun add(word: String) {
            val w = word.trim()
            if (w.isEmpty() || w.lowercase() in setOf("und", "unk", "none", "null", "0", "n/a")) return
            val name = LANG[w.lowercase()] ?: if (w.length > 3) w.replaceFirstChar { it.uppercase() } else w.uppercase()
            if (name !in out) out += name
        }
        fun walk(v: Any?) {
            when (v) {
                is String -> v.split(',', '/', ';', '|').forEach { add(it) }
                is JSONArray -> for (i in 0 until v.length()) walk(v.opt(i))
                is JSONObject -> {
                    val tags = v.optJSONObject("tags")
                    for (key in listOf("language", "lang", "languages")) {
                        val x = v.opt(key)?.takeIf { it != JSONObject.NULL && it.toString().isNotBlank() } ?: tags?.opt(key)?.takeIf { it != JSONObject.NULL && it.toString().isNotBlank() }
                        if (x != null) { walk(x); return }
                    }
                    walk(v.optString("title").ifBlank { v.optString("name") })
                }
                else -> {}
            }
        }
        walk(value)
        return out
    }

    /** What the provider says about a file, one labelled row each. Only what it sent; empty when it said nothing. */
    fun fileRows(ext: String, info: JSONObject?): List<Pair<String, String>> {
        val rows = ArrayList<Pair<String, String>>()
        fun add(label: String, value: String) { if (value.isNotBlank()) rows += label to value }
        add("Container", ext.uppercase())
        if (info == null) return rows
        var v: Any? = info.opt("video")
        if (v is JSONArray) v = v.optJSONObject(0)
        if (v is JSONObject) {
            val w = v.optInt("width"); val h = v.optInt("height")
            if (w > 0 && h > 0) add("Resolution", "${w}x$h") else if (h > 0) add("Resolution", "${h}p")
            v.optString("codec_name").takeIf { it.isNotBlank() }?.let { add("Video", vcodec(it)) }
        }
        val a: Any? = info.opt("audio")
        val first: JSONObject? = if (a is JSONArray) a.optJSONObject(0) else a as? JSONObject
        if (first != null) {
            val c = first.optString("codec_name").takeIf { it.isNotBlank() }?.let { acodec(it) }.orEmpty()
            val ch = layout(first.optInt("channels"))
            add("Audio", (c + if (ch.isNotEmpty()) " $ch" else "").trim())
        }
        val kbps = info.optString("bitrate").toDoubleOrNull() ?: 0.0
        if (kbps > 0) add("Bitrate", if (kbps >= 1000) "%.1f Mbps".format(java.util.Locale.US, kbps / 1000) else "${kbps.toInt()} kbps")
        // A lone "audio" stream is whichever one the provider's scan picked (often not the default track), so its language is not claimed:
        // only languages the provider lists as such (several tracks, or a languages field) are shown.
        val langs = languages(JSONArray().apply {
            if (a is JSONArray && a.length() > 1) put(a)
            for (k in listOf("audio_languages", "audio_language", "languages", "audio_tracks")) info.opt(k)?.takeIf { it != JSONObject.NULL }?.let { put(it) }
        })
        add("Audio languages", langs.joinToString(", "))
        val subs = languages(JSONArray().apply {
            for (k in listOf("subtitles", "subtitle", "subtitle_languages", "subtitle_tracks")) info.opt(k)?.takeIf { it != JSONObject.NULL }?.let { put(it) }
        })
        add("Subtitles", subs.joinToString(", "))
        return rows
    }

    /** When the provider added a film: its "added" (seconds since 1970) as 2026-07-31, "" when absent. */
    fun addedDate(v: String?): String {
        val n = v?.trim()?.toDoubleOrNull()?.toLong() ?: return ""
        if (n <= 86400) return ""
        return java.text.SimpleDateFormat("yyyy-MM-dd", java.util.Locale.US).apply { timeZone = java.util.TimeZone.getTimeZone("UTC") }.format(java.util.Date(n * 1000L))
    }

    /** Each show's trailer address as the provider's last answer gave it, by series id. */
    val trailers = java.util.concurrent.ConcurrentHashMap<String, String>()
    /** A show's own description, as get_series_info gives it (the list the provider sends often leaves it out); filled in when its episodes are loaded. */
    val plots = java.util.concurrent.ConcurrentHashMap<String, String>()

    private val tmdb = Regex("""(image\.tmdb\.org/t/p/)(?:original|[wh]\d+)(/)""")
    /** Providers link TMDB's original size (megabytes each); a card needs a few tens of kilobytes. */
    fun art(url: String?, size: String): String = if (url.isNullOrBlank()) "" else tmdb.replace(url) { "${it.groupValues[1]}$size${it.groupValues[2]}" }

    private fun rating(v: String?): String = v?.trim()?.toDoubleOrNull()?.let { if (it <= 0) "" else "%.1f".format(java.util.Locale.US, it) } ?: ""
    private fun minutes(secs: Int): String {
        val n = secs / 60
        return if (n <= 0) "" else if (n >= 60) "${n / 60}h %02dm".format(n % 60) else "${n}m"
    }
    private fun first(o: JSONObject, key: String): String {
        val a = o.optJSONArray(key)
        return if (a != null && a.length() > 0) a.optString(0) else o.optString(key)
    }

    /** One line for the account: "Active  -  Expires 2026-12-31 (44 days left)  -  Connections 0 / 1". */
    fun account(l: Login): String {
        val ui = JSONObject(api(l, "")).optJSONObject("user_info") ?: return "No account details from this provider"
        val parts = ArrayList<String>()
        parts += ui.optString("status").ifBlank { "Unknown" }
        val exp = ui.optString("exp_date")
        if (exp.isNotEmpty() && exp != "null" && exp.all { it.isDigit() } && exp.toLong() > 0) {
            val left = (exp.toLong() * 1000L - System.currentTimeMillis()) / 86_400_000.0
            val day = java.text.SimpleDateFormat("yyyy-MM-dd", java.util.Locale.US).apply { timeZone = java.util.TimeZone.getTimeZone("UTC") }.format(java.util.Date(exp.toLong() * 1000L))
            parts += if (left >= 0) "Expires $day (${left.toInt()} days left)" else "Expired $day"
        } else if (exp.isNotEmpty() && exp != "null") parts += "Expires $exp" else parts += "No expiry"
        val mx = ui.optString("max_connections")
        if (mx.isNotEmpty() && mx != "null") parts += "Connections ${ui.optString("active_cons").ifBlank { "0" }.takeIf { it != "null" } ?: "0"} / $mx"
        return parts.joinToString("  -  ")
    }

    /** The ids in a provider list, read as a stream so a very large list is never held in memory. */
    private fun idSet(l: Login, action: String, key: String, extra: String = ""): Set<String> {
        val base = l.server.trim().trimEnd('/')
        val out = HashSet<String>()
        Http.open("$base/player_api.php?username=${l.user}&password=${l.pass}&action=$action$extra") { stream ->
            val r = android.util.JsonReader(java.io.InputStreamReader(stream, Charsets.UTF_8))
            if (r.peek() != android.util.JsonToken.BEGIN_ARRAY) return@open
            r.beginArray()
            while (r.hasNext()) {
                if (r.peek() != android.util.JsonToken.BEGIN_OBJECT) { r.skipValue(); continue }
                r.beginObject()
                while (r.hasNext()) {
                    val k = r.nextName()
                    if (k == key && r.peek() != android.util.JsonToken.NULL) { val v = scalar(r); if (v.isNotEmpty() && v != "null") out += v } else r.skipValue()
                }
                r.endObject()
            }
            r.endArray()
        }
        return out
    }

    /** What the provider lists in full, against the same lists category by category. Anything only found by category is missing from search. */
    /** How many movies or shows ("movie" / "series") the provider lists, counted as the list streams in. */
    fun count(l: Login, kind: String): Int =
        if (kind == "movie") idSet(l, "get_vod_streams", "stream_id").size else idSet(l, "get_series", "series_id").size

    fun libraryCheck(l: Login, progress: (String) -> Unit = {}): String {
        val parts = ArrayList<String>(); val gaps = ArrayList<String>(); val fails = ArrayList<String>()
        for ((label, act, cats, key) in listOf(
            listOf("Live", "get_live_streams", "get_live_categories", "stream_id"),
            listOf("Movies", "get_vod_streams", "get_vod_categories", "stream_id"),
            listOf("Shows", "get_series", "get_series_categories", "series_id"))) {
            try {
                progress("Checking $label…")
                val whole = idSet(l, act, key)
                val cat = JSONArray(api(l, cats))
                val union = HashSet<String>()
                for (i in 0 until cat.length()) {
                    progress("Checking $label… group ${i + 1} of ${cat.length()}")
                    val id = cat.optJSONObject(i)?.optString("category_id").orEmpty(); if (id.isEmpty()) continue
                    union += idSet(l, act, key, "&category_id=$id")
                }
                parts += "$label ${"%,d".format(whole.size)}"
                val miss = (union - whole).size
                if (miss > 0) gaps += "${"%,d".format(miss)} ${label.lowercase()}"
            } catch (e: Throwable) { fails += "$label failed (${e.message ?: e.javaClass.simpleName})" }
        }
        if (parts.isEmpty()) return fails.firstOrNull() ?: "The provider gave no lists"
        return parts.joinToString(", ") + (if (gaps.isNotEmpty()) " (missing from All: ${gaps.joinToString(", ")})" else " - none missing") +
            (if (fails.isNotEmpty()) "; " + fails.joinToString("; ") else "")
    }

    /** Seconds the provider's own wall clock is ahead of UTC (its "time_now" against its "timestamp_now"), or null when it does not say.
     *  Catch-up addresses are stamped in that clock, not the phone's or TV's. */
    fun serverClockOffset(l: Login): Long? = try {
        val si = JSONObject(api(l, "")).optJSONObject("server_info")
        val real = si?.optString("timestamp_now")?.toLongOrNull()
        val f = java.text.SimpleDateFormat("yyyy-MM-dd HH:mm:ss", java.util.Locale.US).apply { timeZone = java.util.TimeZone.getTimeZone("UTC") }
        val wall = si?.optString("time_now")?.let { f.parse(it) }?.time?.div(1000L)
        if (real == null || wall == null) null
        else (Math.round((wall - real) / 900.0) * 900L).takeIf { Math.abs(it) <= 14 * 3600L }       // a time zone: quarter hours
    } catch (_: Exception) { null }

    private fun api(l: Login, action: String, extra: String = ""): String {
        val base = l.server.trim().trimEnd('/')
        return Http.get("$base/player_api.php?username=${l.user}&password=${l.pass}" + (if (action.isEmpty()) "" else "&action=$action") + extra)
    }

    // ---- the lists kept on disk. The groups and each group's titles change rarely, so they are saved the first time they are read: the next time
    // they come up at once from the file, and a copy older than LIST_FRESH is renewed in the background for the time after.
    /** The folder for the saved lists (set once, by the app). */
    @Volatile var cacheDir: java.io.File? = null
    private const val LIST_FRESH = 6L * 3_600_000L          // younger than this: used as it is
    private const val LIST_KEEP = 7L * 86_400_000L          // older than this: not used at all
    private val listRefreshing = java.util.concurrent.ConcurrentHashMap.newKeySet<String>()

    private fun listKey(l: Login, action: String, extra: String) = "${l.server.trim().lowercase()}|${l.user}|$action|$extra"
    private fun listFile(l: Login, action: String, extra: String): java.io.File? {
        val d = cacheDir ?: return null
        val k = listKey(l, action, extra)
        return java.io.File(d, "l-" + Integer.toHexString(k.hashCode()) + "-" + k.length + ".gz")
    }
    private fun listSave(f: java.io.File, key: String, text: String) {
        if (text.trim().length < 3 || !text.trimStart().startsWith("[")) return          // only a real, non-empty list: never an error page or an empty answer
        val tmp = java.io.File(f.path + ".tmp")
        try {
            f.parentFile?.mkdirs()
            java.io.OutputStreamWriter(java.util.zip.GZIPOutputStream(java.io.FileOutputStream(tmp).buffered(64 * 1024)), Charsets.UTF_8).use { w -> w.write(key); w.write("\n"); w.write(text) }
            if (!tmp.renameTo(f)) { f.delete(); tmp.renameTo(f) }
        } catch (_: Throwable) { try { tmp.delete() } catch (_: Throwable) {} }
    }
    /** The saved copy's text, or null when there is none, it is for something else, or it is too old. */
    private fun listRead(f: java.io.File, key: String): String? = try {
        if (!f.exists() || System.currentTimeMillis() - f.lastModified() >= LIST_KEEP) null
        else java.util.zip.GZIPInputStream(f.inputStream().buffered(64 * 1024)).bufferedReader(Charsets.UTF_8).use { r -> if (r.readLine() == key) r.readText() else null }
    } catch (_: Throwable) { try { f.delete() } catch (_: Throwable) {}; null }

    /** [api] for a list that is kept: the saved copy when there is one (renewed behind it when it is getting old), else the provider's, which is then saved. */
    private fun listApi(l: Login, action: String, extra: String = ""): String {
        val f = listFile(l, action, extra) ?: return api(l, action, extra)
        val key = listKey(l, action, extra)
        val saved = listRead(f, key)
        if (saved != null) {
            if (System.currentTimeMillis() - f.lastModified() >= LIST_FRESH && listRefreshing.add(key)) {
                Thread {
                    try { listSave(f, key, api(l, action, extra)) } catch (_: Throwable) { } finally { listRefreshing.remove(key) }
                }.apply { isDaemon = true; priority = Thread.MIN_PRIORITY }.start()
            }
            return saved
        }
        return api(l, action, extra).also { listSave(f, key, it) }
    }
    /** Throws the saved lists away (the next read fetches them again). */
    fun forgetLists() { try { cacheDir?.listFiles()?.forEach { it.delete() } } catch (_: Throwable) {} }

    fun categories(l: Login, kind: String): List<VodCat> {
        val a = JSONArray(listApi(l, if (kind == "movie") "get_vod_categories" else "get_series_categories"))
        val out = ArrayList<VodCat>()
        for (i in 0 until a.length()) {
            val o = a.optJSONObject(i) ?: continue
            val id = o.optString("category_id")
            if (id.isNotEmpty()) out += VodCat(id, o.optString("category_name").trim().ifEmpty { "?" })
        }
        return out          // the provider's own order; orderCats applies the setting
    }

    /** Provider's order, or A to Z. */
    fun orderCats(cats: List<VodCat>, mode: String): List<VodCat> = if (mode == "az") cats.sortedBy { it.name.lowercase() } else cats

    private fun row(o: JSONObject, movie: Boolean): VodItem? {
        val id = o.optString(if (movie) "stream_id" else "series_id")
        if (id.isEmpty()) return null
        val year = listOf("year", "releaseDate", "release_date").map { o.optString(it) }.firstOrNull { it.isNotBlank() }.orEmpty().take(4)
        return VodItem(
            id = id, kind = if (movie) "movie" else "series",
            name = o.optString("name").trim().ifEmpty { id },
            icon = art(o.optString(if (movie) "stream_icon" else "cover"), "w342"),
            rating = rating(o.optString("rating")), year = year,
            plot = o.optString("plot"), cast = o.optString("cast"), director = o.optString("director"),
            genre = o.optString("genre"), backdrop = art(first(o, "backdrop_path"), "w1280"),
            duration = minutes((o.optString("episode_run_time").toDoubleOrNull() ?: 0.0).toInt() * 60),
            ext = o.optString("container_extension"),
            addedTs = listOf("added", "last_modified").map { o.optString(it).toDoubleOrNull()?.toLong() ?: 0L }.firstOrNull { it > 0 } ?: 0L,
        )
    }

    fun items(l: Login, kind: String, cat: String?): List<VodItem> {
        val movie = kind == "movie"
        val extra = if (cat == null) "" else "&category_id=$cat"
        // a group's titles are kept on disk; "everything" (tens of thousands) is not: it is streamed for search elsewhere
        val a = JSONArray(if (cat == null) api(l, if (movie) "get_vod_streams" else "get_series", extra) else listApi(l, if (movie) "get_vod_streams" else "get_series", extra))
        val out = ArrayList<VodItem>(a.length())
        for (i in 0 until a.length()) a.optJSONObject(i)?.let { row(it, movie) }?.let { out += it }
        return out
    }

    /** Whole-list read for search: streamed, and only the few fields a result row shows, so a big provider list never sits in memory as JSON. */
    fun slim(l: Login, kind: String): List<VodItem> {
        val movie = kind == "movie"
        val base = l.server.trim().trimEnd('/')
        val url = "$base/player_api.php?username=${l.user}&password=${l.pass}&action=${if (movie) "get_vod_streams" else "get_series"}"
        val idKey = if (movie) "stream_id" else "series_id"; val artKey = if (movie) "stream_icon" else "cover"
        val out = ArrayList<VodItem>()
        Http.open(url) { stream ->
            val r = android.util.JsonReader(java.io.InputStreamReader(stream, Charsets.UTF_8))
            if (r.peek() != android.util.JsonToken.BEGIN_ARRAY) return@open
            r.beginArray()
            while (r.hasNext()) {
                if (r.peek() != android.util.JsonToken.BEGIN_OBJECT) { r.skipValue(); continue }
                var id = ""; var name = ""; var icon = ""; var rate = ""; var ext = ""; var year = ""
                r.beginObject()
                while (r.hasNext()) {
                    val k = r.nextName()
                    if (r.peek() == android.util.JsonToken.NULL) { r.skipValue(); continue }
                    when (k) {
                        idKey -> id = scalar(r)
                        "name" -> name = scalar(r)
                        artKey -> icon = scalar(r)
                        "rating" -> rate = scalar(r)
                        "container_extension" -> ext = scalar(r)
                        "year", "releaseDate", "release_date" -> { val v = scalar(r); if (year.isEmpty()) year = v.take(4) }
                        else -> r.skipValue()
                    }
                }
                r.endObject()
                if (id.isNotEmpty()) out += VodItem(id = id, kind = kind, name = name.trim().ifEmpty { id }, icon = art(icon, "w342"), rating = rating(rate), year = year, ext = ext)
            }
            r.endArray()
        }
        return out
    }
    /** The [n] most recently added films or shows (by the provider's "added" time), read as a stream so only those few are ever kept in memory. */
    fun newest(l: Login, kind: String, n: Int): List<VodItem> {
        val movie = kind == "movie"
        val base = l.server.trim().trimEnd('/')
        val url = "$base/player_api.php?username=${l.user}&password=${l.pass}&action=${if (movie) "get_vod_streams" else "get_series"}"
        val idKey = if (movie) "stream_id" else "series_id"; val artKey = if (movie) "stream_icon" else "cover"
        val heap = java.util.PriorityQueue<VodItem>(n + 2, compareBy<VodItem> { it.addedTs })      // the oldest of those kept is on top
        Http.open(url) { stream ->
            val r = android.util.JsonReader(java.io.InputStreamReader(stream, Charsets.UTF_8))
            if (r.peek() != android.util.JsonToken.BEGIN_ARRAY) return@open
            r.beginArray()
            while (r.hasNext()) {
                if (r.peek() != android.util.JsonToken.BEGIN_OBJECT) { r.skipValue(); continue }
                var id = ""; var name = ""; var icon = ""; var rate = ""; var ext = ""; var year = ""; var added = 0L
                r.beginObject()
                while (r.hasNext()) {
                    val k = r.nextName()
                    if (r.peek() == android.util.JsonToken.NULL) { r.skipValue(); continue }
                    when (k) {
                        idKey -> id = scalar(r)
                        "name" -> name = scalar(r)
                        artKey -> icon = scalar(r)
                        "rating" -> rate = scalar(r)
                        "container_extension" -> ext = scalar(r)
                        "year", "releaseDate", "release_date" -> { val s = scalar(r); if (year.isEmpty()) year = s.take(4) }
                        "added", "last_modified" -> { val t = scalar(r).toDoubleOrNull()?.toLong() ?: 0L; if (t > added) added = t }
                        else -> r.skipValue()
                    }
                }
                r.endObject()
                if (id.isNotEmpty() && icon.isNotBlank() && (heap.size < n || added > (heap.peek()?.addedTs ?: 0L))) {
                    heap += VodItem(id = id, kind = kind, name = name.trim().ifEmpty { id }, icon = art(icon, "w342"), rating = rating(rate), year = year, ext = ext, addedTs = added)
                    if (heap.size > n) heap.poll()
                }
            }
            r.endArray()
        }
        return heap.sortedByDescending { it.addedTs }
    }

    /** A plain value as text; "" for null, and for a list or an object, which are passed over. */
    fun scalar(r: android.util.JsonReader): String = when (r.peek()) {
        android.util.JsonToken.STRING, android.util.JsonToken.NUMBER -> r.nextString()
        android.util.JsonToken.BOOLEAN -> r.nextBoolean().toString()
        else -> { r.skipValue(); "" }
    }

    /** What the provider says about one movie; the list rows carry almost nothing. */
    fun detail(l: Login, item: VodItem): VodItem {
        if (item.kind != "movie") return item
        val data = JSONObject(api(l, "get_vod_info", "&vod_id=${item.id}"))
        val info = data.optJSONObject("info") ?: return item
        fun s(vararg k: String) = k.map { info.optString(it) }.firstOrNull { it.isNotBlank() && it != "null" }.orEmpty()
        val secs = info.optString("duration_secs").toDoubleOrNull()?.toInt() ?: 0
        return item.copy(
            plot = s("plot", "description").ifEmpty { item.plot },
            cast = s("cast", "actors").ifEmpty { item.cast },
            director = s("director").ifEmpty { item.director },
            genre = s("genre").ifEmpty { item.genre },
            duration = minutes(secs).ifEmpty { s("duration").ifEmpty { item.duration } },
            backdrop = art(first(info, "backdrop_path"), "w1280").ifEmpty { item.backdrop },
            rating = rating(info.optString("rating")).ifEmpty { item.rating },
            year = s("releasedate", "release_date").take(4).ifEmpty { item.year },
            file = fileInfo(item.ext.ifBlank { data.optJSONObject("movie_data")?.optString("container_extension").orEmpty() }, info),
            trailer = trailerUrl(s("youtube_trailer", "trailer")),
            released = s("releasedate", "release_date").takeIf { it.length > 4 }.orEmpty(),
            country = s("country"), age = s("age", "mpaa_rating"),
            original = s("o_name").takeIf { !it.equals(item.name, true) }.orEmpty(),
            added = addedDate(data.optJSONObject("movie_data")?.optString("added")),
            fileRows = fileRows(item.ext.ifBlank { data.optJSONObject("movie_data")?.optString("container_extension").orEmpty() }, info),
        )
    }

    /** Genre, cast, director, country, year and rating of one show, as the provider describes it (for recommendations). */
    fun seriesDetail(l: Login, item: VodItem): VodItem {
        val info = JSONObject(api(l, "get_series_info", "&series_id=${item.id}")).optJSONObject("info") ?: return item
        fun s(vararg k: String) = k.map { info.optString(it) }.firstOrNull { it.isNotBlank() && it != "null" }.orEmpty()
        return item.copy(genre = s("genre").ifEmpty { item.genre }, cast = s("cast", "actors").ifEmpty { item.cast },
            director = s("director").ifEmpty { item.director }, country = s("country"),
            year = s("releaseDate", "releasedate", "release_date").take(4).ifEmpty { item.year },
            rating = rating(info.optString("rating")).ifEmpty { item.rating })
    }

    fun episodes(l: Login, seriesId: String): List<Episode> {
        val data = JSONObject(api(l, "get_series_info", "&series_id=$seriesId"))
        val info = data.optJSONObject("info")
        trailers[seriesId] = trailerUrl(info?.optString("youtube_trailer")?.ifBlank { null } ?: info?.optString("trailer"))
        listOf("plot", "description", "overview").firstNotNullOfOrNull { k -> info?.optString(k)?.takeIf { it.isNotBlank() && it != "null" } }?.let { plots[seriesId] = it }
        val cover = art(info?.optString("cover")?.ifBlank { null } ?: info?.let { first(it, "backdrop_path") }, "w300")
        val eps = data.opt("episodes")
        val groups = ArrayList<Pair<Int, JSONArray>>()
        when (eps) {
            is JSONObject -> eps.keys().forEach { k -> eps.optJSONArray(k)?.let { groups += (k.toIntOrNull() ?: 0) to it } }
            is JSONArray -> for (i in 0 until eps.length()) { eps.optJSONArray(i)?.let { groups += (i + 1) to it } }
        }
        val out = ArrayList<Episode>()
        for ((season, rows) in groups) for (i in 0 until rows.length()) {
            val e = rows.optJSONObject(i) ?: continue
            val id = e.optString("id")
            if (id.isEmpty()) continue
            val inf = e.optJSONObject("info")
            val n = e.optString("episode_num").toIntOrNull() ?: 0
            val img = inf?.optString("movie_image")?.ifBlank { null } ?: inf?.optString("cover_big")?.ifBlank { null }
            out += Episode(
                id = id, season = e.optString("season").toIntOrNull() ?: season, num = n,
                title = e.optString("title").ifBlank { "Episode $n" },
                plot = listOf("plot", "description", "overview", "synopsis").firstNotNullOfOrNull { key -> inf?.optString(key)?.takeIf { it.isNotBlank() } }.orEmpty(),
                icon = art(img ?: cover, "w300"), big = art(img ?: cover, "w780"),
                dur = inf?.optString("duration").orEmpty(),
                air = (inf?.optString("releasedate")?.ifBlank { null } ?: inf?.optString("air_date").orEmpty()).take(10),
                ext = e.optString("container_extension"),
                file = fileInfo(e.optString("container_extension"), inf),
                fileRows = fileRows(e.optString("container_extension"), inf),
                ownPicture = img != null,
            )
        }
        return out.sortedWith(compareBy({ it.season }, { it.num }))
    }

    fun movieUrl(l: Login, id: String, ext: String) = "${l.server.trim().trimEnd('/')}/movie/${l.user}/${l.pass}/$id.${ext.ifBlank { "mp4" }}"
    fun episodeUrl(l: Login, id: String, ext: String) = "${l.server.trim().trimEnd('/')}/series/${l.user}/${l.pass}/$id.${ext.ifBlank { "mp4" }}"

    // Favourites are kept as small snapshots so they show without asking the provider.
    fun encode(i: VodItem) = listOf(i.id, i.name, i.icon, i.ext, i.rating, i.year, i.genre, i.plot).joinToString("\u001e") { it.replace("\u001e", " ").replace("\u001f", " ") }
    fun decode(kind: String, s: String): VodItem? {
        val p = s.split("\u001e")
        if (p.size < 8) return null
        return VodItem(p[0], kind, p[1], p[2], rating = p[4], year = p[5], genre = p[6], plot = p[7], ext = p[3])
    }
}
