package app.armchair.tv

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject

data class Login(val kind: String, val server: String, val user: String, val pass: String)

/** One saved playlist. [refresh]: never, start, 6h, 12h, 24h. */
data class Saved(
    val id: String, val name: String, val kind: String, val server: String,
    val user: String = "", val pass: String = "", val epg: String = "", val refresh: String = "never",
) {
    fun toLogin() = Login(kind, server, user, pass)
}

data class FavList(val name: String, val keys: List<String>)

class Store(ctx: Context) {
    private val p = ctx.getSharedPreferences("armchair", Context.MODE_PRIVATE)

    fun pref(k: String, d: String): String = p.getString("ui_$k", "")?.ifEmpty { d } ?: d
    fun setPref(k: String, v: String) = p.edit().putString("ui_$k", v).apply()
    /** Every setting that has been changed (name to value), for the settings file. */
    fun allPrefs(): Map<String, String> = p.all.entries.filter { it.key.startsWith("ui_") && it.value is String && (it.value as String).isNotEmpty() }.associate { it.key.removePrefix("ui_") to it.value as String }

    fun login(): Login? {
        val kind = p.getString("kind", null) ?: return null
        return Login(kind, p.getString("server", "") ?: "", p.getString("user", "") ?: "", p.getString("pass", "") ?: "")
    }

    fun save(l: Login) = p.edit()
        .putString("kind", l.kind).putString("server", l.server)
        .putString("user", l.user).putString("pass", l.pass).apply()

    /** Forget everything this store holds: settings, playlists, favourites, history, resume points (Settings > Reset everything). Written at once. */
    fun wipe() { p.edit().clear().commit() }

    /** Forget the login only; favourites and history stay. */
    fun clear() = p.edit().remove("kind").remove("server").remove("user").remove("pass").apply()

    fun playlists(): List<Saved> {
        val out = ArrayList<Saved>()
        try {
            val a = JSONArray(p.getString("playlists", "[]"))
            for (i in 0 until a.length()) {
                val o = a.getJSONObject(i)
                out += Saved(o.getString("id"), o.optString("name"), o.optString("kind", "xtream"), o.optString("server"),
                    o.optString("user"), o.optString("pass"), o.optString("epg"), o.optString("refresh", "never"))
            }
        } catch (_: Exception) {}
        if (out.isEmpty()) login()?.let {   // the single login of earlier versions
            val s = Saved(java.util.UUID.randomUUID().toString(), hostOf(it.server), it.kind, it.server, it.user, it.pass)
            out += s; setPlaylists(out); setActiveId(s.id); clear()   // moved into the list; the old single login must not come back after a delete
        }
        return out
    }
    fun setPlaylists(l: List<Saved>) {
        if (l.isEmpty()) clear()
        val a = JSONArray()
        for (s in l) a.put(JSONObject().put("id", s.id).put("name", s.name).put("kind", s.kind).put("server", s.server)
            .put("user", s.user).put("pass", s.pass).put("epg", s.epg).put("refresh", s.refresh))
        p.edit().putString("playlists", a.toString()).apply()
    }
    fun activeId(): String? = p.getString("active", null)
    fun setActiveId(id: String?) { p.edit().putString("active", id).apply() }

    var lastChannel: String?
        get() = p.getString("last", null)
        set(v) { p.edit().putString("last", v).apply() }

    var lastGroup: String?
        get() = p.getString("group", null)
        set(v) { p.edit().putString("group", v).apply() }

    var autoResume: Boolean
        get() = p.getBoolean("resume", false)
        set(v) { p.edit().putBoolean("resume", v).apply() }

    /** Hours before the guide is fetched again; 0 = at every start. */
    var guideHours: Int
        get() = p.getInt("guideHours", 24)
        set(v) { p.edit().putInt("guideHours", v).apply() }

    var clock24: Boolean
        get() = p.getBoolean("clock24", true)
        set(v) { p.edit().putBoolean("clock24", v).apply() }

    var sortAz: Boolean
        get() = p.getBoolean("sortAz", false)
        set(v) { p.edit().putBoolean("sortAz", v).apply() }

    fun hiddenGroups(): Set<String> = p.getStringSet("hidden", emptySet())?.toSet() ?: emptySet()
    fun setHiddenGroups(s: Set<String>) = p.edit().putStringSet("hidden", s).apply()

    fun vodFavs(kind: String): List<String> = (p.getString("vf_$kind", "") ?: "").split('\u001f').filter { it.isNotEmpty() }
    fun setVodFavs(kind: String, l: List<String>) = p.edit().putString("vf_$kind", l.joinToString("\u001f")).apply()
    fun lastVodCat(kind: String): String? = p.getString("vc_$kind", null)
    fun setLastVodCat(kind: String, id: String) = p.edit().putString("vc_$kind", id).apply()

    /** Named favourite lists; the first is the main one. The old single set becomes it. */
    fun favLists(): List<FavList> {
        val out = ArrayList<FavList>()
        try {
            val a = JSONArray(p.getString("favlists", "[]"))
            for (i in 0 until a.length()) {
                val o = a.getJSONObject(i); val k = o.getJSONArray("k")
                out += FavList(o.getString("n"), List(k.length()) { k.getString(it) })
            }
        } catch (_: Exception) {}
        if (out.isEmpty()) out += FavList("Favourites", favs().toList())
        return out
    }
    fun setFavLists(l: List<FavList>) {
        val a = JSONArray()
        for (f in l) a.put(JSONObject().put("n", f.name).put("k", JSONArray(f.keys)))
        p.edit().putString("favlists", a.toString()).apply()
    }

    fun vodProgress(id: String): Pair<Long, Long>? {
        val q = p.getString("pg_$id", null)?.split('|') ?: return null
        val a = q.getOrNull(0)?.toLongOrNull() ?: return null
        val b = q.getOrNull(1)?.toLongOrNull() ?: return null
        return a to b
    }
    fun setVodProgress(id: String, pos: Long, dur: Long) = p.edit().putString("pg_$id", "$pos|$dur|${System.currentTimeMillis()}").apply()
    /** Episodes and films watched to the end (a tick in the episode list), with when. */
    fun watched(id: String): Boolean = p.contains("wd_$id")
    fun setWatched(id: String, on: Boolean) = p.edit().apply { if (on) putLong("wd_$id", System.currentTimeMillis()) else remove("wd_$id") }.apply()
    /** When a title last moved in Continue watching (to clear it by age). */
    fun setContStamp(itemId: String) = p.edit().putLong("cts_$itemId", System.currentTimeMillis()).apply()
    /** Forgets what was watched since [cut] (0 = everything): resume points, ticks and the Continue watching titles. */
    fun clearWatchedSince(cut: Long) {
        val e = p.edit()
        for ((k, v) in p.all) {
            when {
                k.startsWith("pg_") -> { val ts = (v as? String)?.split('|')?.getOrNull(2)?.toLongOrNull() ?: 0L; if (cut == 0L || ts >= cut) e.remove(k) }
                k.startsWith("wd_") -> { val ts = (v as? Long) ?: 0L; if (cut == 0L || ts >= cut) e.remove(k) }
                k.startsWith("cts_") -> { val ts = (v as? Long) ?: 0L; if (cut == 0L || ts >= cut) e.remove(k) }
                k.startsWith("le_") && cut == 0L -> e.remove(k)
            }
        }
        e.apply()
    }
    fun contStamp(itemId: String): Long = p.getLong("cts_$itemId", 0L)
    fun clearVodProgress(id: String) = p.edit().remove("pg_$id").apply()
    fun continueList(kind: String): List<String> = (p.getString("ct_$kind", "") ?: "").split('\u001f').filter { it.isNotEmpty() }
    fun setContinueList(kind: String, l: List<String>) = p.edit().putString("ct_$kind", l.joinToString("\u001f")).apply()
    /** What was watched and how far (for Recommended for you), per playlist. */
    fun taste(pid: String): String = p.getString("taste_$pid", "") ?: ""
    fun setTaste(pid: String, s: String) = p.edit().putString("taste_$pid", s).apply()
    fun lastEpisode(showId: String): String? = p.getString("le_$showId", null)
    fun setLastEpisode(showId: String, epId: String) = p.edit().putString("le_$showId", epId).apply()

    fun favs(): Set<String> = p.getStringSet("favs", emptySet())?.toSet() ?: emptySet()
    fun setFavs(s: Set<String>) = p.edit().putStringSet("favs", s).apply()

    fun recents(): List<String> = (p.getString("recents", "") ?: "").split('\u001f').filter { it.isNotEmpty() }
    fun recentTimes(): Map<String, Long> = (p.getString("recent_at", "") ?: "").split('\u001f').mapNotNull { e -> e.split('\u001e').takeIf { it.size == 2 }?.let { it[0] to (it[1].toLongOrNull() ?: 0L) } }.toMap()
    fun setRecentTimes(m: Map<String, Long>) = p.edit().putString("recent_at", m.entries.joinToString("\u001f") { it.key + "\u001e" + it.value }).apply()
    fun setRecents(l: List<String>) = p.edit().putString("recents", l.joinToString("\u001f")).apply()
    /** What was searched for, newest first (not part of the settings export). */
    fun searches(): List<String> = (p.getString("searches", "") ?: "").split('\u001f').filter { it.isNotEmpty() }
    fun setSearches(l: List<String>) = p.edit().putString("searches", l.joinToString("\u001f")).apply()
}

fun hostOf(url: String): String = try { java.net.URI(if ("://" in url) url else "http://$url").host ?: url } catch (_: Exception) { url }
