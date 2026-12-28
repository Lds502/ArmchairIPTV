package app.armchair.tv

import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.Request
import org.json.JSONObject
import java.io.File
import java.security.MessageDigest

/** Something the person can act on: a key TMDB refuses, or no way to reach it. */
class TmdbError(msg: String) : Exception(msg)

/** One episode as TMDB has it. [still] holds "{size}" where the image size goes. */
data class TmdbEp(val title: String, val plot: String, val still: String, val dur: String, val air: String)

/**
 * Extra details from TMDB (themoviedb.org): description, cast, director, genres, rating and backdrop of
 * a movie or show, and each episode's title, description, picture, length and air date, for what the
 * provider leaves out. Needs the person's own TMDB API key (v3). Every answer is kept on disk, so a
 * title is looked up once, not on every visit. Same behaviour as the desktop app's tmdb.py.
 */
object Tmdb {
    const val API = "https://api.themoviedb.org/3"
    const val IMG = "https://image.tmdb.org/t/p/"
    private const val DAY = 86_400_000L
    private const val KEEP = 30 * DAY          // what was found stays this long
    private const val KEEP_MISSING = 2 * DAY   // "not on TMDB" is asked again sooner

    val LANGS = listOf(
        "en-GB" to "English (UK)", "en-US" to "English (US)", "de-DE" to "Deutsch", "fr-FR" to "Français",
        "es-ES" to "Español", "it-IT" to "Italiano", "nl-NL" to "Nederlands", "pt-PT" to "Português",
        "pl-PL" to "Polski", "sv-SE" to "Svenska",
    )
    val MODES = listOf("fill" to "Keep the provider's, fill the gaps", "prefer" to "Prefer TMDB's")

    // ---- names

    private val tags = Regex("[\\[{][^\\]}]*[\\]}]")
    private val yearRe = Regex("\\((19\\d\\d|20\\d\\d)\\)")
    private val trail = Regex("\\s*\\((?:[A-Z]{2,3}|multi[- ]?subs?|dual audio|dubbed|subbed|uhd|4k|hd)\\)\\s*$", RegexOption.IGNORE_CASE)
    private val prefix = Regex("^\\s*[A-Z0-9][A-Z0-9+&-]{0,9}\\s*(?:[-:|]\\s+|\\|\\s*)")
    private val episodeTag = Regex("\\s*-?\\s*S\\d{1,3}\\s*E\\d{1,4}\\b.*$", RegexOption.IGNORE_CASE)
    private val genericTitle = Regex("^\\s*(?:episode|ep\\.?|folge|épisode|episodio)\\s*\\d+\\s*$", RegexOption.IGNORE_CASE)
    private val genericTagged = Regex("\\bS\\d{1,3}\\s*E\\d{1,4}\\b.*-\\s*(?:episode\\s*\\d+)?\\s*$", RegexOption.IGNORE_CASE)

    /** A provider's name for a title ("EN - This City Is Ours (2025) (GB)") as TMDB can find it: ("This City Is Ours", 2025). */
    fun searchTitle(name: String): Pair<String, Int?> {
        var s = tags.replace(name, " ")
        repeat(3) {
            val t = prefix.replaceFirst(s, "")
            if (t == s || t.isBlank()) return@repeat
            s = t
        }
        var year: Int? = null
        yearRe.find(s)?.let { year = it.groupValues[1].toInt(); s = s.substring(0, it.range.first) + " " + s.substring(it.range.last + 1) }
        s = episodeTag.replace(s, "")
        repeat(3) { val t = trail.replace(s, ""); if (t == s) return@repeat; s = t }
        s = s.replace(Regex("\\s+"), " ").trim(' ', '-', ':', '|')
        return s to year
    }

    fun genericEpisodeTitle(t: String): Boolean = t.isBlank() || genericTitle.matches(t.trim()) || genericTagged.containsMatchIn(t.trim())

    // ---- merging

    private fun pick(mine: String, theirs: String, mode: String): String = when {
        mode == "prefer" -> theirs.ifBlank { mine }
        else -> mine.ifBlank { theirs }
    }

    /** The movie or show with TMDB's details laid in ("fill" keeps the provider's, "prefer" takes TMDB's). */
    fun mergeDetail(i: VodItem, t: Map<String, String>, mode: String): VodItem = i.copy(
        plot = pick(i.plot, t["plot"].orEmpty(), mode), cast = pick(i.cast, t["cast"].orEmpty(), mode),
        director = pick(i.director, t["director"].orEmpty(), mode), genre = pick(i.genre, t["genre"].orEmpty(), mode),
        rating = pick(i.rating, t["rating"].orEmpty(), mode), year = pick(i.year, t["year"].orEmpty(), mode),
        duration = pick(i.duration, t["duration"].orEmpty(), mode), backdrop = pick(i.backdrop, t["backdrop"].orEmpty(), mode),
    )

    /** The provider's episodes with TMDB's laid in; episodes TMDB doesn't know stay as they are. */
    fun mergeEpisodes(eps: List<Episode>, seasons: Map<Int, Map<Int, TmdbEp>>, mode: String): List<Episode> = eps.map { e ->
        val t = seasons[e.season]?.get(e.num) ?: return@map e
        var out = e.copy(plot = pick(e.plot, t.plot, mode), dur = pick(e.dur, t.dur, mode), air = pick(e.air, t.air, mode))
        if (t.title.isNotBlank() && (mode == "prefer" || genericEpisodeTitle(e.title))) out = out.copy(title = t.title)
        if (t.still.isNotBlank() && (mode == "prefer" || !e.ownPicture))      // a picture the provider gave for this episode stays in "fill"
            out = out.copy(icon = t.still.replace("{size}", "w300"), big = t.still.replace("{size}", "w780"))
        out
    }

    // ---- the client

    private fun minutes(n: Int): String = if (n <= 0) "" else if (n >= 60) "${n / 60}h ${"%02d".format(n % 60)}m" else "${n}m"

    /** Asks TMDB, keeping every answer in [cache] so the next ask costs nothing. */
    class Client(val key: String, val lang: String, private val cache: File?, private val fetch: ((String) -> String?)? = null, private val now: () -> Long = System::currentTimeMillis) {
        init { cache?.mkdirs() }

        private fun http(url: String): String? {
            val req = Request.Builder().url(url.toHttpUrl()).header("Accept", "application/json").header("User-Agent", "ArmchairIPTV").build()
            try {
                Http.client.newCall(req).execute().use { r ->
                    when {
                        r.code == 401 -> throw TmdbError("TMDB does not accept that API key")
                        r.code == 404 -> return null
                        r.code == 429 -> throw TmdbError("TMDB says too many requests, try again in a moment")
                        !r.isSuccessful -> throw TmdbError("TMDB answered ${r.code}")
                    }
                    return r.body?.string()
                }
            } catch (e: TmdbError) { throw e } catch (e: java.io.IOException) {
                val why = when (e) {
                    is java.net.UnknownHostException -> "the name api.themoviedb.org can't be looked up (DNS)"
                    is java.net.SocketTimeoutException -> "it didn't answer in time (a VPN or firewall may be blocking it)"
                    is javax.net.ssl.SSLException -> "the secure connection failed (check the date and time)"
                    is java.net.ConnectException -> "the connection was refused"
                    else -> e.javaClass.simpleName
                }
                throw TmdbError("Can't reach TMDB: $why")
            }
        }

        private fun enc(s: String) = java.net.URLEncoder.encode(s, "UTF-8")

        private fun file(shown: String): File? {
            val h = MessageDigest.getInstance("SHA-1").digest(shown.toByteArray()).joinToString("") { "%02x".format(it) }.take(24)
            return cache?.let { File(it, "$h.json") }
        }

        /** The decoded answer for [path], from disk when it is there and not stale; null when TMDB doesn't have it. */
        private fun get(path: String, vararg params: Pair<String, String>): JSONObject? {
            val q = (params.filter { it.second.isNotEmpty() }.sortedBy { it.first } + ("language" to lang)).joinToString("&") { "${it.first}=${enc(it.second)}" }
            val shown = "$API$path?$q"                          // what is kept: no key in it
            val f = file(shown)
            if (f != null && f.exists()) try {
                val hit = JSONObject(f.readText())
                val age = now() - hit.optLong("t")
                val found = !hit.isNull("d")
                if (age < (if (found) KEEP else KEEP_MISSING)) return hit.optJSONObject("d")
            } catch (_: Exception) {}
            val body = (fetch ?: this::http)("$shown&api_key=${enc(key)}")
            val data = body?.let { JSONObject(it) }
            if (f != null) try { f.writeText(JSONObject().put("t", now()).put("d", data ?: JSONObject.NULL).toString()) } catch (_: Exception) {}
            return data
        }

        /** "" when the key works, else what is wrong with it. */
        fun check(): String = try { (fetch ?: this::http)("$API/configuration?api_key=${enc(key)}"); "" } catch (e: TmdbError) { e.message.orEmpty() }

        private fun best(rs: List<JSONObject>, year: Int?): JSONObject {
            fun yr(r: JSONObject) = (r.optString("release_date").ifEmpty { r.optString("first_air_date") }).take(4).toIntOrNull()
            if (year != null) {
                rs.firstOrNull { yr(it) == year }?.let { return it }
                rs.firstOrNull { yr(it) == year - 1 || yr(it) == year + 1 }?.let { return it }
            }
            return rs.first()
        }

        /** TMDB's number for a "movie" or "tv" title, or null. */
        fun find(kind: String, title: String, year: Int?): Int? {
            if (title.isEmpty()) return null
            val yk = if (kind == "tv") "first_air_date_year" else "year"
            for (y in if (year != null) listOf(year, null) else listOf(null)) {
                val d = get("/search/$kind", "query" to title, "include_adult" to "false", yk to (y?.toString() ?: ""))
                val arr = d?.optJSONArray("results") ?: continue
                val rs = (0 until arr.length()).mapNotNull { arr.optJSONObject(it) }
                if (rs.isNotEmpty()) {
                    val b = best(rs, year)
                    if (year != null) {      // a year is known: another year's namesake is not this title (better no picture than somebody else's)
                        val by = (b.optString("release_date").ifEmpty { b.optString("first_air_date") }).take(4).toIntOrNull()
                        if (by == null || Math.abs(by - year) > 1) continue
                    }
                    return b.optInt("id").takeIf { it > 0 }
                }
            }
            return null
        }

        /** The details of one title, only the fields TMDB has: plot, cast, director, genre, rating, year, duration, backdrop. */
        fun details(kind: String, id: Int): Map<String, String> {
            val d = get("/$kind/$id", "append_to_response" to "credits,external_ids") ?: return emptyMap()
            val credits = d.optJSONObject("credits")
            fun names(a: org.json.JSONArray?, limit: Int, ok: (JSONObject) -> Boolean = { true }): String {
                val out = ArrayList<String>()
                for (i in 0 until (a?.length() ?: 0)) { val o = a!!.optJSONObject(i) ?: continue; if (ok(o) && o.optString("name").isNotEmpty()) out += o.optString("name"); if (out.size >= limit) break }
                return out.joinToString(", ")
            }
            val movie = kind == "movie"
            val director = if (movie) names(credits?.optJSONArray("crew"), 5) { it.optString("job") == "Director" } else names(d.optJSONArray("created_by"), 5)
            val mins = if (movie) d.optInt("runtime") else d.optJSONArray("episode_run_time")?.optInt(0) ?: 0
            val date = d.optString("release_date").ifEmpty { d.optString("first_air_date") }
            val votes = d.optDouble("vote_average", 0.0)
            val out = mapOf(
                "plot" to d.optString("overview"), "cast" to names(credits?.optJSONArray("cast"), 8), "director" to director,
                "genre" to names(d.optJSONArray("genres"), 10), "rating" to if (votes > 0) "%.1f".format(java.util.Locale.US, votes) else "",
                "year" to date.take(4), "duration" to minutes(mins),
                "backdrop" to d.optString("backdrop_path").takeIf { it.isNotEmpty() && it != "null" }?.let { "${IMG}w1280$it" }.orEmpty(),
            )
            // the title's IMDb number: movies carry it at the top, shows under external_ids
            val tt = d.optString("imdb_id").ifEmpty { d.optJSONObject("external_ids")?.optString("imdb_id").orEmpty() }
            return (out + ("imdb" to if (tt.startsWith("tt")) tt else "")).filterValues { it.isNotEmpty() }
        }

        // ---- the IMDb number of a title, for the poster grids: "tt0111161", or "" when it cannot be told safely.
        // A name is only taken when TMDB has a title spelled the same (its own or its original one); with a year known it has to be that
        // year or one either side; and when the choice is left to chance (no year, two equally popular titles of that name) the answer is
        // "" - a blank is better than somebody else's rating.
        private fun loose(s: String): String = buildString { for (c in s) if (c in 'A'..'Z') append(c + 32) else if (c in 'a'..'z' || c in '0'..'9' || c.code >= 0x80) append(c) }

        private fun findSure(kind: String, title: String, year: Int?, providerRating: Double): Int? {
            val want = loose(title); if (want.isEmpty()) return null
            val yk = if (kind == "tv") "first_air_date_year" else "year"
            val arr = get("/search/$kind", "query" to title, "include_adult" to "false", yk to (year?.toString() ?: ""))?.optJSONArray("results") ?: return null
            class C(val id: Int, val score: Int, val pop: Double)
            val ok = ArrayList<C>()
            for (i in 0 until arr.length()) {
                val r = arr.optJSONObject(i) ?: continue
                val a = loose(r.optString("title").ifEmpty { r.optString("name") }); val b = loose(r.optString("original_title").ifEmpty { r.optString("original_name") })
                if (a != want && b != want) continue                    // not the same name
                var score = 0
                val y = (r.optString("release_date").ifEmpty { r.optString("first_air_date") }).take(4).toIntOrNull()
                if (year != null) { if (y == null || Math.abs(y - year) > 1) continue; if (y == year) score += 2 }
                val votes = r.optDouble("vote_average", 0.0)
                if (providerRating > 0 && votes > 0 && Math.abs(votes - providerRating) <= 0.5) score += 1      // providers copy these
                val id = r.optInt("id").takeIf { it > 0 } ?: continue
                ok += C(id, score, r.optDouble("popularity", 0.0))
            }
            if (ok.isEmpty()) return null
            ok.sortWith(compareByDescending<C> { it.score }.thenByDescending { it.pop })
            if (ok.size > 1 && ok[0].score == ok[1].score && year == null && ok[0].pop < 2 * ok[1].pop) return null       // a coin flip
            return ok[0].id
        }

        /** "tt0111161" for a "movie" or "tv" title the provider calls [name], or "". */
        fun imdbId(kind: String, name: String, year: Int?, providerRating: Double = 0.0): String {
            val (title, y) = searchTitle(name)
            var id: Int? = null
            for (v in Imdb.variants(title)) { id = findSure(kind, v, year ?: y, providerRating); if (id != null) break }      // "Name (Second name)": as given, without the brackets, then the second name
            if (id == null) return ""
            val d = (if (kind == "movie") get("/movie/$id") else get("/tv/$id/external_ids")) ?: return ""
            return d.optString("imdb_id").takeIf { it.startsWith("tt") }.orEmpty()
        }

        /** One season's episodes by number. */
        fun season(tv: Int, n: Int): Map<Int, TmdbEp> {
            val arr = get("/tv/$tv/season/$n")?.optJSONArray("episodes") ?: return emptyMap()
            val out = HashMap<Int, TmdbEp>()
            for (i in 0 until arr.length()) {
                val e = arr.optJSONObject(i) ?: continue
                val num = e.optInt("episode_number", -1).takeIf { it >= 0 } ?: continue
                val still = e.optString("still_path").takeIf { it.isNotEmpty() && it != "null" }
                out[num] = TmdbEp(e.optString("name"), e.optString("overview"), still?.let { "$IMG{size}$it" }.orEmpty(),
                    minutes(e.optInt("runtime")), e.optString("air_date").take(10).takeIf { it != "null" }.orEmpty())
            }
            return out
        }

        /** Everything TMDB has about a movie ("movie") or show ("tv") the provider calls [name]. */
        fun forTitle(kind: String, name: String, year: Int?): Map<String, String> {
            val (title, y) = searchTitle(name)
            val id = find(kind, title, year ?: y) ?: return emptyMap()
            return details(kind, id)
        }

        /** {season: {episode: ...}} for the seasons asked for. */
        fun forEpisodes(name: String, year: Int?, seasons: List<Int>): Map<Int, Map<Int, TmdbEp>> {
            val (title, y) = searchTitle(name)
            val id = find("tv", title, year ?: y) ?: return emptyMap()
            return seasons.filter { it >= 0 }.associateWith { season(id, it) }
        }
    }
}
