package app.armchair.tv

import java.text.SimpleDateFormat
import java.util.*

/** Finding a match on the channels: what a team search means, and which channels could be showing sport. */
object Sport {
    private val ALIASES: Map<String, List<String>> = mapOf(
        "newcastle" to listOf("newcastle", "nufc", "newcastle utd"),
        "newcastle united" to listOf("newcastle", "nufc"),
        "man utd" to listOf("manchester united", "man utd", "man united"),
        "man united" to listOf("manchester united", "man utd", "man united"),
        "manchester united" to listOf("manchester united", "man utd", "man united"),
        "man city" to listOf("manchester city", "man city"),
        "manchester city" to listOf("manchester city", "man city"),
        "spurs" to listOf("tottenham", "spurs"),
        "tottenham" to listOf("tottenham", "spurs"),
        "wolves" to listOf("wolverhampton", "wolves"),
        "forest" to listOf("nottingham forest", "nott'm forest"),
        "villa" to listOf("aston villa"),
        "west ham" to listOf("west ham"),
        "palace" to listOf("crystal palace"),
        "brighton" to listOf("brighton", "brighton & hove", "brighton and hove"),
        "leeds" to listOf("leeds"),
        "barca" to listOf("barcelona", "barca"),
        "barcelona" to listOf("barcelona", "barca"),
        "real" to listOf("real madrid"),
        "atletico" to listOf("atletico", "atlético"),
        "bayern" to listOf("bayern", "bayern munich", "bayern münchen"),
        "dortmund" to listOf("dortmund", "borussia dortmund", "bvb"),
        "psg" to listOf("psg", "paris saint-germain", "paris saint germain", "paris sg"),
        "inter" to listOf("inter", "internazionale", "inter milan"),
        "milan" to listOf("ac milan", "milan"),
        "juve" to listOf("juventus", "juve"),
        "celtic" to listOf("celtic"),
        "rangers" to listOf("rangers"),
        "england" to listOf("england"),
        "wales" to listOf("wales"),
        "scotland" to listOf("scotland"),
        "ireland" to listOf("ireland"),
        "lakers" to listOf("lakers", "los angeles lakers")
    )
    private val SPLIT = Regex("\\s+(?:v|vs\\.?|versus|x|-|–)\\s+", RegexOption.IGNORE_CASE)
    private val SUFFIX = Regex("\\s+(?:a?fc|utd|united|town|city)$", RegexOption.IGNORE_CASE)
    private val VS = Regex("\\b(?:v|vs\\.?)\\b", RegexOption.IGNORE_CASE)
    private val WORDS = listOf("sport", "espn", "dazn", "bein", "tnt", "eurosport", "premier", "football", "soccer", "match", "arena", "ppv", "event",
        "fight", "nba", "nfl", "nhl", "mlb", "ufc", "wwe", "motogp", "f1", "cricket", "rugby", "golf", "tennis", "viaplay", "canal+", "movistar",
        "setanta", "sportsnet", "kayo", "eleven", "spotv", "optus", "sky sp", "bt sp", "laliga", "bundesliga", "serie a", "ligue", "champions",
        "europa", "liga", "league")

    /** "Newcastle v Chelsea" -> one list of names per side. */
    fun parse(query: String): List<List<String>> {
        val q = query.trim().lowercase()
        if (q.isEmpty()) return emptyList()
        return SPLIT.split(q).map { it.trim() }.filter { it.isNotEmpty() }.map { part ->
            val names = ALIASES[part]?.toMutableList() ?: mutableListOf()
            for (n in listOf(part, SUFFIX.replace(part, ""))) if (n.isNotEmpty() && n !in names) names += n
            names
        }
    }
    fun terms(sides: List<List<String>>): List<String> = sides.flatten().distinct()
    fun sidesIn(text: String, sides: List<List<String>>): Int { val t = text.lowercase(); return sides.count { s -> s.any { it in t } } }

    fun isSportChannel(c: Channel): Boolean {
        if (c.vod) return false
        if (Groups.classify(c.group) in listOf("Sports", "Pay per view & events")) return true
        val n = c.name.lowercase()
        return WORDS.any { it in n } || VS.containsMatchIn(n)
    }

    class Hit(val channel: Channel, val title: String, val start: Long, val stop: Long, val sides: Int, val byName: Boolean)

    /** What is on the sports channels in the next three days that names a side, soonest first. */
    fun search(query: String, channels: List<Channel>, epg: EpgIndex?, now: Long): List<Hit> {
        val sides = parse(query)
        if (sides.isEmpty()) return emptyList()
        val lo = now - 1_800_000L; val hi = now + 3 * 86_400_000L
        val found = HashMap<String, Hit>()
        fun add(c: Channel, title: String, start: Long, stop: Long, byName: Boolean) {
            val n = maxOf(sidesIn(title, sides), sidesIn(c.name, sides)); if (n == 0) return
            val key = c.id + "|" + start / 60_000L
            val old = found[key]; if (old != null && old.sides >= n) return
            found[key] = Hit(c, title, start, stop, n, byName)
        }
        val cand = channels.filter { isSportChannel(it) }
        for (c in cand) if (sidesIn(c.name, sides) > 0) add(c, c.name, now, now + 7_200_000L, true)
        if (epg != null) for (c in cand) for (p in epg.list(c)) {
            if (p.stop > lo && p.start < hi && sidesIn(p.title + " " + p.desc, sides) > 0) add(c, p.title, p.start, p.stop, false)
        }
        return found.values.sortedWith(compareBy<Hit>({ it.byName }, { Math.abs(it.start - now) }, { -it.sides }, { it.title })).take(120)
    }

    fun whenText(start: Long, stop: Long, now: Long, clock: (Long) -> String): String {
        if (now in start until stop) return "On now until " + clock(stop)
        val d = start - now
        if (d in 1..5_400_000L) return "Starts in ${d / 60_000L + 1} min (${clock(start)})"
        val a = Calendar.getInstance().apply { timeInMillis = now }; val b = Calendar.getInstance().apply { timeInMillis = start }
        if (a.get(Calendar.YEAR) == b.get(Calendar.YEAR) && a.get(Calendar.DAY_OF_YEAR) == b.get(Calendar.DAY_OF_YEAR)) return "Today " + clock(start)
        return SimpleDateFormat("EEE ", Locale.getDefault()).format(Date(start)) + clock(start)
    }
}
