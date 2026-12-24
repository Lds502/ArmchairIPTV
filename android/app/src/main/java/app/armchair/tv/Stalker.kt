package app.armchair.tv

import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.Request
import org.json.JSONArray
import org.json.JSONObject

/**
 * Stalker / Ministra portals ("MAC portal" providers): live channels only.
 *
 * A portal is one JSON endpoint (portal.php, or server/load.php) that a set-top box talks to. The box
 * introduces itself by its MAC address, gets a token from a handshake and sends it with every call;
 * every answer is {"js": ...}. Streams are asked for (create_link) rather than built, because a portal
 * hands out short-lived links and a channel's own cmd often only names it.
 *
 * Channel addresses are kept as "stalker:<cmd>" and turned into a real link when played ([link]).
 */
object Stalker {
    // What the portal sees is a MAG250 set-top box: portals serve nothing to a player they don't know.
    private const val UA = "Mozilla/5.0 (QtEmbedded; U; Linux; C) AppleWebKit/533.3 (KHTML, like Gecko) MAG200 stbapp ver: 2 rev: 250 Safari/533.3"
    private const val X_UA = "Model: MAG250; Link: WiFi"
    private const val FIRMWARE = "ImageDescription: 0.2.18-r23-250; ImageDate: Fri Jan 15 15:20:44 EET 2016; PORTAL version: 5.6.1; API Version: JS API version: 343; STB API version: 146; Player Engine version: 0x58c"
    private val tails = listOf("/portal.php", "/server/load.php")
    private val authFailed = Regex("authori[sz]ation\\s+failed|unauthori[sz]ed", RegexOption.IGNORE_CASE)
    private val url = Regex("^[a-z][a-z0-9+.-]*://\\S+$", RegexOption.IGNORE_CASE)

    private class Auth(val endpoint: String, val token: String)
    private val auths = HashMap<String, Auth>()

    /** The API endpoints a portal address may stand for, likeliest first (the address given is the box's page, e.g. /c/). */
    fun endpoints(server: String): List<String> {
        var s = server.trim()
        if (s.isEmpty()) return emptyList()
        if ("://" !in s) s = "http://$s"
        val u = s.toHttpUrlOrNull() ?: return emptyList()
        val origin = "${u.scheme}://${u.host}:${u.port}"
        var path = u.encodedPath.trimEnd('/')
        val out = ArrayList<String>()
        var named = false
        for (t in tails) if (path.lowercase().endsWith(t)) { out += origin + path; path = path.dropLast(t.length); named = true; break }
        if (!named) path = path.replace(Regex("/c(?:/[^/]*)?$", RegexOption.IGNORE_CASE), "")
        path = path.trimEnd('/')
        val bases = if (path.lowercase().endsWith("/stalker_portal")) listOf(path, path.dropLast("/stalker_portal".length)) else listOf(path, "$path/stalker_portal")
        for (b in bases) for (t in tails) if (origin + b + t !in out) out += origin + b + t
        return out
    }

    private fun root(endpoint: String): String = tails.firstOrNull { endpoint.endsWith(it) }?.let { endpoint.dropLast(it.length) } ?: endpoint.trimEnd('/')

    fun normalMac(mac: String): String {
        val d = mac.filter { it.isDigit() || it in 'a'..'f' || it in 'A'..'F' }
        return if (d.length != 12) mac.trim().uppercase() else d.chunked(2).joinToString(":").uppercase()
    }

    /** One call: the parsed answer, or null when the portal refused the token. Network trouble throws IOException; anything else odd IllegalStateException. */
    private fun request(endpoint: String, mac: String, params: Map<String, String>, token: String?): JSONObject? {
        val b = endpoint.toHttpUrl().newBuilder()
        for ((k, v) in params) b.addQueryParameter(k, v)
        b.addQueryParameter("JsHttpRequest", "1-xml")
        val req = Request.Builder().url(b.build()).header("User-Agent", UA).header("X-User-Agent", X_UA)
            .header("Referer", root(endpoint) + "/c/").header("Cookie", "mac=$mac; stb_lang=en; timezone=UTC")
            .apply { if (!token.isNullOrEmpty()) header("Authorization", "Bearer $token") }.build()
        Http.client.newCall(req).execute().use { r ->
            if (r.code == 401 || r.code == 403) return null
            if (!r.isSuccessful) error("HTTP ${r.code}")
            val text = r.body?.string().orEmpty()
            val o = try { JSONObject(text) } catch (e: Exception) {
                if (authFailed.containsMatchIn(text.take(300))) return null     // Ministra answers an expired token with a bare line
                error("The portal didn't answer in the usual way")
            }
            if (!o.has("js") && authFailed.containsMatchIn(o.optString("text") + o.optString("error"))) return null
            return o
        }
    }

    private fun login(server: String, mac: String): Auth {
        var refused = false
        var found: Triple<String, String, String>? = null
        for (ep in endpoints(server)) {
            val o = try { request(ep, mac, mapOf("type" to "stb", "action" to "handshake", "token" to ""), null) }
                catch (e: java.io.IOException) { throw e }          // the host itself is down: so is every path
                catch (e: IllegalStateException) { continue }       // no portal API at this path
            if (o == null) { refused = true; continue }
            val js = o.optJSONObject("js")
            val token = js?.optString("token").orEmpty()
            if (token.isNotEmpty()) { found = Triple(ep, token, js?.optString("random").orEmpty()); break }
        }
        if (found == null) error(if (refused) "The portal refused this MAC address" else "No portal answers at that address")
        val (ep, token, random) = found
        val p = mutableMapOf("type" to "stb", "action" to "get_profile", "hd" to "1", "ver" to FIRMWARE, "num_banks" to "2", "sn" to "",
            "stb_type" to "MAG250", "image_version" to "218", "video_out" to "hdmi", "device_id" to "", "device_id2" to "",
            "signature" to "", "auth_second_step" to "1", "hw_version" to "1.7-BD-00", "not_valid_token" to "0")
        if (random.isNotEmpty()) p["metrics"] = JSONObject().put("mac", mac).put("sn", "").put("model", "MAG250").put("type", "STB").put("uid", "").put("random", random).toString()
        val prof = request(ep, mac, p, token) ?: error("The portal refused this MAC address")
        val js = prof.optJSONObject("js")
        if (js == null || js.length() == 0) error("The portal doesn't know this MAC address")
        if (js.optString("blocked") in listOf("1", "true")) error(js.optString("block_msg").ifBlank { "This MAC address is blocked" })
        if (js.optString("status").toDoubleOrNull()?.toInt().let { it != null && it != 0 }) error(js.optString("msg").ifBlank { "The portal didn't accept this MAC address" })
        return Auth(ep, token).also { auths[server + "|" + mac] = it }
    }

    /** One call, logged in first; a refused token (they expire) is renewed and the call made once more. */
    private fun call(server: String, mac: String, params: Map<String, String>): Any? {
        val key = server + "|" + mac
        var auth = auths[key] ?: login(server, mac)
        for (again in 0..1) {
            val o = request(auth.endpoint, mac, params, auth.token)
            if (o != null) return o.opt("js")
            if (again == 1) break
            auths.remove(key); auth = login(server, mac)
        }
        error("The portal refused this MAC address")
    }

    private fun logo(value: String, base: String): String {
        val s = value.trim()
        return when {
            s.isEmpty() || "://" in s -> s
            "/" !in s -> "$base/misc/logos/320/$s"           // Ministra names a logo by file
            s.startsWith("/") -> base.toHttpUrlOrNull()?.let { "${it.scheme}://${it.host}:${it.port}$s" } ?: s
            else -> "$base/$s"
        }
    }

    fun load(server: String, mac: String): Playlist {
        val m = normalMac(mac)
        val genres = HashMap<String, String>()
        val gjs = call(server, m, mapOf("type" to "itv", "action" to "get_genres"))
        val ga = (gjs as? JSONObject)?.optJSONArray("data") ?: gjs as? JSONArray
        if (ga != null) for (i in 0 until ga.length()) ga.optJSONObject(i)?.let { g -> genres[g.optString("id")] = g.optString("title").ifBlank { g.optString("name") } }
        val js = call(server, m, mapOf("type" to "itv", "action" to "get_all_channels"))
        val data = (js as? JSONObject)?.optJSONArray("data") ?: js as? JSONArray ?: JSONArray()
        val base = root(auths[server + "|" + m]?.endpoint ?: endpoints(server).firstOrNull().orEmpty())
        val out = ArrayList<Channel>(data.length())
        for (i in 0 until data.length()) {
            val c = data.optJSONObject(i) ?: continue
            val id = c.optString("id")
            if (id.isBlank()) continue
            var cmd = c.optString("cmd")
            if (cmd.isBlank()) cmd = c.optJSONArray("cmds")?.optJSONObject(0)?.optString("url").orEmpty()
            val days = if (listOf("tv_archive", "archive", "enable_tv_archive").any { c.optString(it) in listOf("1", "true") })
                maxOf(1, Math.ceil((c.optString("tv_archive_duration").toDoubleOrNull() ?: 0.0) / 24).toInt()) else 0
            out += Channel(id = id, name = c.optString("name").trim().ifBlank { "?" }, group = genres[c.optString("tv_genre_id")]?.ifBlank { null } ?: "Other",
                logo = logo(c.optString("logo"), base).ifBlank { null }, url = "stalker:$cmd", epgId = c.optString("xmltv_id").ifBlank { null },
                streamId = id, num = c.optString("number").toDoubleOrNull()?.toInt() ?: (out.size + 1), archiveDays = days)
        }
        return Playlist(out, null)
    }

    /** The cmd a portal names a channel by as a plain address ("ffmpeg http://..." has the player named first). */
    private fun strip(cmd: String): String {
        val s = cmd.trim()
        val head = s.substringBefore(' ')
        return if (' ' in s && "://" !in head) s.substringAfter(' ').trim() else s
    }

    /** A playable address for a channel's cmd, or null. Portals hand out short-lived links, so this runs each time a channel starts. */
    fun link(server: String, mac: String, cmd: String): String? {
        val m = normalMac(mac)
        return try {
            val js = call(server, m, mapOf("type" to "itv", "action" to "create_link", "cmd" to cmd, "series" to "", "forced_storage" to "",
                "disable_ad" to "0", "download" to "0", "force_ch_link_check" to "0"))
            val got = if (js is JSONObject) js.optString("cmd") else js?.toString().orEmpty()
            strip(got).takeIf { url.matches(it) } ?: strip(cmd).takeIf { it.startsWith("http", true) && !it.contains("localhost") && !it.contains("127.0.0.1") }
        } catch (e: Exception) { strip(cmd).takeIf { it.startsWith("http", true) && !it.contains("localhost") && !it.contains("127.0.0.1") } }
    }
}
