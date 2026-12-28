package app.armchair.tv

import org.json.JSONArray
import org.json.JSONObject

/**
 * Recommended for you: what to watch next, worked out from what you have watched.
 * Everything stays on this device. The same maths as the desktop app:
 * a finished film counts for far more than one dropped after five minutes, a show
 * counts more with each episode seen, older viewing fades (half-life three months),
 * and genre, director, cast and decade are each matched.
 */
object Reco {
    const val MIN_TITLES = 3
    const val MIN_WEIGHT = 0.4
    private const val HALF_LIFE_MS = 90.0 * 86400_000.0
    private const val MAX = 300
    private val FACET_W = mapOf("genre" to 1.0, "director" to 1.2, "cast" to 0.6, "decade" to 0.3, "country" to 1.0, "source" to 0.5)
    /** Taken off a title whose country is known and is none of the countries you watch. */
    private const val FOREIGN = 0.6

    class Entry(
        val kind: String, val id: String, var frac: Double = 0.0, var done: List<String> = emptyList(), var at: Long = 0L,
        var genre: String = "", var cast: String = "", var director: String = "", var year: String = "", var rating: String = "",
        var cat: String = "", var name: String = "", var country: String = "",
    ) {
        val hasFacets get() = genre.isNotBlank() || cast.isNotBlank() || director.isNotBlank()
    }

    /** The title facts the scoring reads, from a list row. */
    data class Meta(val genre: String = "", val cast: String = "", val director: String = "", val year: String = "", val rating: String = "",
                    val country: String = "", val name: String = "") {
        val hasFacets get() = genre.isNotBlank() || cast.isNotBlank() || director.isNotBlank()
    }
    fun metaOf(i: VodItem) = Meta(i.genre, i.cast, i.director, i.year, i.rating, i.country, i.name)
    fun metaOf(e: Entry) = Meta(e.genre, e.cast, e.director, e.year, e.rating, e.country, e.name)

    private val SPLIT = Regex("[,/|;&]|\\band\\b", RegexOption.IGNORE_CASE)
    private fun split(v: String): List<String> =
        SPLIT.split(v).map { it.trim().lowercase() }.filter { it.isNotEmpty() && it.length <= 40 }.distinct()

    private val COUNTRIES = mapOf(
        "uk" to "gb", "united kingdom" to "gb", "great britain" to "gb", "england" to "gb", "scotland" to "gb", "wales" to "gb",
        "usa" to "us", "united states" to "us", "united states of america" to "us", "america" to "us",
        "south korea" to "kr", "korea" to "kr", "republic of korea" to "kr", "japan" to "jp", "france" to "fr", "germany" to "de",
        "spain" to "es", "italy" to "it", "canada" to "ca", "australia" to "au", "new zealand" to "nz", "ireland" to "ie", "india" to "in",
        "china" to "cn", "hong kong" to "hk", "taiwan" to "tw", "thailand" to "th", "sweden" to "se", "norway" to "no", "denmark" to "dk",
        "finland" to "fi", "netherlands" to "nl", "belgium" to "be", "brazil" to "br", "mexico" to "mx", "turkey" to "tr", "poland" to "pl",
        "russia" to "ru", "israel" to "il", "south africa" to "za", "argentina" to "ar", "colombia" to "co", "iceland" to "is",
    )
    private val CODES = COUNTRIES.values.toSet() + "uk"
    private val ALIAS = mapOf("nf" to "netflix", "nflx" to "netflix", "netflix" to "netflix", "amz" to "amazon", "amazon" to "amazon", "prime" to "amazon",
        "atvp" to "apple", "atv" to "apple", "atv+" to "apple", "apple" to "apple", "appletv" to "apple", "dsnp" to "disney",
        "dsny" to "disney", "disney" to "disney", "hbo" to "hbo", "hmax" to "hbo", "max" to "hbo", "hulu" to "hulu", "pcok" to "peacock",
        "peacock" to "peacock", "pmtp" to "paramount", "paramount" to "paramount", "cr" to "crunchyroll", "bbc" to "bbc",
        "itv" to "itv", "c4" to "channel4", "ch4" to "channel4")
    private val TAG = Regex("^\\s*\\[?([A-Za-z0-9+]{1,10}(?:-[A-Za-z0-9+]{1,10})?)\\]?\\s*(?:[-\u2013|:]\\s+|[|:])")

    /** Where a title is from: the provider's country field, a (GB) in the name, or a UK - tag at its start. */
    fun countries(m: Meta): List<String> {
        val out = ArrayList<String>()
        fun add(x: String) {
            val t = COUNTRIES[x.trim().lowercase()] ?: x.trim().lowercase()
            if (t.isNotEmpty() && t !in out && t.length <= 30) out += t
        }
        split(m.country).forEach { add(it) }
        Regex("\\(([A-Z]{2})\\)").findAll(m.name).forEach { add(it.groupValues[1]) }
        TAG.find(m.name)?.groupValues?.get(1)?.takeIf { it.lowercase() in CODES }?.let { add(it) }
        return out.take(3)
    }

    /** Which service or group a title comes from, as its name says: "NF - ", "AMZ - ", "Apple TV+ - ". */
    fun source(m: Meta): List<String> {
        val t = TAG.find(m.name)?.groupValues?.get(1)?.lowercase() ?: return emptyList()
        if (t in CODES) return emptyList()      // that is a country, not a service
        return listOf(ALIAS[t] ?: t)
    }

    fun facets(m: Meta): Map<String, List<String>> {
        val y = Regex("^\\d{4}").find(m.year.trim())?.value?.toIntOrNull()
        return mapOf("genre" to split(m.genre), "director" to split(m.director).take(2), "cast" to split(m.cast).take(6),
            "decade" to if (y != null) listOf("${y / 10 * 10}s") else emptyList(), "country" to countries(m), "source" to source(m))
    }

    /** How much one remembered title says about your taste, 0..1. */
    fun weight(e: Entry): Double {
        var f = e.frac.coerceIn(0.0, 1.0)
        if (f >= 0.85) f = 1.0
        val n = e.done.size
        return if (e.kind == "series") { if (n > 0) minOf(1.0, 0.45 + 0.2 * n) else f * 0.8 } else f
    }

    fun seen(l: List<Entry>): Set<String> = l.filter { weight(it) >= MIN_WEIGHT }.map { it.kind + it.id }.toSet()
    fun ready(l: List<Entry>) = seen(l).size >= MIN_TITLES

    fun topCats(l: List<Entry>, kind: String, n: Int = 4): List<String> {
        val t = HashMap<String, Double>()
        for (e in l) if (e.kind == kind && e.cat.isNotEmpty()) t[e.cat] = (t[e.cat] ?: 0.0) + weight(e)
        return t.entries.sortedByDescending { it.value }.take(n).map { it.key }
    }

    /** Titles watched before the provider was asked for genre and the rest. */
    fun missing(l: List<Entry>): List<Entry> = l.filter { !it.hasFacets && weight(it) >= 0.1 }

    /** The profile knows something about what you like (a genre, director, cast or country), not only how long you watched. */
    fun hasTaste(p: Profile) = listOf("genre", "director", "cast", "country").any { p.p[it].orEmpty().isNotEmpty() }

    class Profile(val total: Double, val p: Map<String, Map<String, Double>>)

    fun profile(l: List<Entry>, now: Long = System.currentTimeMillis()): Profile {
        val sums = FACET_W.keys.associateWith { HashMap<String, Double>() }
        var total = 0.0
        for (e in l) {
            var w = weight(e)
            if (w < 0.05) continue
            w *= Math.pow(0.5, maxOf(0L, now - (if (e.at > 0) e.at else now)) / HALF_LIFE_MS)
            total += w
            for ((f, toks) in facets(metaOf(e))) { val s = sums.getValue(f); for (t in toks.toSet()) s[t] = (s[t] ?: 0.0) + w }
        }
        if (total <= 0) return Profile(0.0, FACET_W.keys.associateWith { emptyMap<String, Double>() })
        return Profile(total, sums.mapValues { (_, d) -> d.mapValues { it.value / total } })
    }

    /** How well a title fits, and the genre that fits best. */
    fun score(m: Meta, prof: Profile): Pair<Double, String> {
        var s = 0.0; var why = ""; var best = 0.0
        for ((f, toks) in facets(m)) {
            val shares = prof.p[f].orEmpty()
            s += FACET_W.getValue(f) * minOf(1.0, toks.sumOf { shares[it] ?: 0.0 })
            if (f == "genre") for (t in toks) if ((shares[t] ?: 0.0) > best) { best = shares[t] ?: 0.0; why = t }
        }
        m.rating.toDoubleOrNull()?.let { s += 0.25 * it.coerceIn(0.0, 10.0) / 10.0 }
        val mine = prof.p["country"].orEmpty(); val theirs = countries(m)
        if (mine.isNotEmpty() && theirs.isNotEmpty() && theirs.none { (mine[it] ?: 0.0) > 0.0 }) s -= FOREIGN     // from somewhere you do not watch
        return s to why.replaceFirstChar { it.uppercase() }
    }

    class Ranked(val rows: List<VodItem>, val unknown: List<VodItem>)

    /** The best [limit] of [pool] for this profile, and the films whose genre is not known yet (best guess first) for look-up. */
    fun rank(pool: List<VodItem>, prof: Profile, seen: Set<String>, metaOf: (VodItem) -> Meta, limit: Int = 80, minRating: Double = 0.0, ratingOf: (VodItem) -> String = { it.rating }): Ranked {
        class S(val s: Double, val i: Int, val r: VodItem)
        val scored = ArrayList<S>(); val unknown = ArrayList<S>(); val done = HashSet<String>()
        pool.forEachIndexed { i, r ->
            val key = r.kind + r.id
            if (key in seen || !done.add(key)) return@forEachIndexed
            val m = metaOf(r)
            val s = S(score(m, prof).first, i, r)
            scored += s
            if (!m.hasFacets) unknown += s
        }
        val cmp = compareBy<S>({ -it.s }, { it.i })
        var sorted = scored.sortedWith(cmp)
        if (minRating > 0) {            // only what the provider rates at or above this (one it does not rate stays)
            val good = sorted.filter { val v = ratingOf(it.r).toDoubleOrNull() ?: 0.0; v <= 0.0 || v >= minRating }
            if (good.size >= 12) sorted = good      // unless that leaves too little to choose from
        }
        return Ranked(sorted.take(limit).map { it.r }, unknown.sortedWith(cmp).map { it.r })
    }

    // ---- keeping it
    fun encode(l: List<Entry>): String {
        val a = JSONArray()
        for (e in l.take(MAX)) a.put(JSONObject().put("k", e.kind).put("i", e.id).put("f", e.frac).put("d", JSONArray(e.done)).put("a", e.at)
            .put("g", e.genre).put("c", e.cast).put("r", e.director).put("y", e.year).put("t", e.rating).put("p", e.cat).put("n", e.name).put("o", e.country))
        return a.toString()
    }

    fun decode(s: String): MutableList<Entry> {
        val out = ArrayList<Entry>()
        try {
            val a = JSONArray(s.ifEmpty { "[]" })
            for (n in 0 until a.length()) {
                val o = a.optJSONObject(n) ?: continue
                val k = o.optString("k"); val id = o.optString("i")
                if (id.isEmpty() || (k != "movie" && k != "series")) continue
                val d = o.optJSONArray("d")
                out += Entry(k, id, o.optDouble("f", 0.0), List(d?.length() ?: 0) { d!!.getString(it) }, o.optLong("a"),
                    o.optString("g"), o.optString("c"), o.optString("r"), o.optString("y"), o.optString("t"), o.optString("p"), o.optString("n"), o.optString("o"))
            }
        } catch (_: Exception) {}
        return out
    }

    /** Notes that [item] is being watched, [frac] of the way; [ep] names a show's episode. Newest first. */
    fun record(l: MutableList<Entry>, item: VodItem, meta: Meta, frac: Double, ep: String?, cat: String, now: Long = System.currentTimeMillis()) {
        val i = l.indexOfFirst { it.kind == item.kind && it.id == item.id }
        val e = if (i >= 0) l.removeAt(i) else Entry(item.kind, item.id)
        e.frac = maxOf(e.frac, Math.round(frac.coerceIn(0.0, 1.0) * 1000) / 1000.0)
        if (ep != null && frac >= 0.6 && ep !in e.done) e.done = (e.done + ep).takeLast(40)
        if (e.genre.isBlank()) e.genre = meta.genre.take(200)
        if (e.cast.isBlank()) e.cast = meta.cast.take(200)
        if (e.director.isBlank()) e.director = meta.director.take(200)
        if (e.year.isBlank()) e.year = meta.year.take(200)
        if (e.rating.isBlank()) e.rating = meta.rating.take(200)
        if (e.country.isBlank()) e.country = meta.country.take(200)
        if (e.name.isBlank()) e.name = item.name.take(200)
        if (cat.isNotEmpty()) e.cat = cat
        e.at = now
        l.add(0, e)
        while (l.size > MAX) l.removeAt(l.size - 1)
    }
}
