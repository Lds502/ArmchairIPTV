package app.armchair.tv

import org.json.JSONArray
import java.io.File
import java.security.MessageDigest

/**
 * The "a newer version is out" check: GitHub's list of releases, whether one is newer than the running version, the file for this
 * system, and the download checked against the release's SHA256SUMS file. The desktop app does the same (core/update.h).
 * Nothing here touches the network or the screen; [AppModel] fetches the text and downloads the file.
 */
object Updater {
    const val RELEASES_URL = "https://api.github.com/repos/Lds502/ArmchairIPTV/releases?per_page=15"
    const val SUMS_NAME = "SHA256SUMS"
    const val APK_NAME = "ArmchairIPTV-android.apk"

    class Asset(val name: String, val url: String, val size: Long)
    class Release(val tag: String, val notes: String, val page: String, val prerelease: Boolean, val assets: List<Asset>)

    /** What to offer: the release, its version as numbers ("0.9.3"), the apk and the checksum list (null when the release lacks them). */
    class Offer(val release: Release, val version: String, val file: Asset?, val sums: Asset?) {
        /** Installing by itself needs both an apk and a list of checksums to check it against. */
        val canInstall: Boolean get() = file != null && sums != null
    }

    /** "v0.9.2", "0.9.2" or "0.10" as numbers; null when there are none. Anything after the numbers ("-beta") is ignored. */
    fun parseVersion(s: String): List<Int>? {
        var i = 0
        while (i < s.length && (s[i] == 'v' || s[i] == 'V' || s[i] == ' ')) i++
        if (i >= s.length || !s[i].isDigit()) return null
        val out = ArrayList<Int>()
        while (i < s.length) {
            var v = 0L
            while (i < s.length && s[i].isDigit()) { if (v < 100_000_000L) v = v * 10 + (s[i] - '0'); i++ }
            out.add(v.toInt())
            if (i + 1 < s.length && s[i] == '.' && s[i + 1].isDigit()) i++ else break
        }
        return out
    }

    /** -1, 0 or 1; a missing number counts as 0 (0.9 equals 0.9.0). Something that is not a version is older than any version. */
    fun compare(a: String, b: String): Int {
        val x = parseVersion(a); val y = parseVersion(b)
        if (x == null || y == null) return if ((x == null) == (y == null)) 0 else if (x != null) 1 else -1
        for (i in 0 until maxOf(x.size, y.size)) {
            val p = x.getOrElse(i) { 0 }; val q = y.getOrElse(i) { 0 }
            if (p != q) return if (p < q) -1 else 1
        }
        return 0
    }

    /** GitHub's /releases answer; drafts (not visible without a login anyway) are left out. Empty when the text is not that. */
    fun parseReleases(body: String): List<Release> {
        val out = ArrayList<Release>()
        val arr = try { JSONArray(body) } catch (_: Exception) { return out }
        for (i in 0 until arr.length()) {
            val o = arr.optJSONObject(i) ?: continue
            if (o.optBoolean("draft", false)) continue
            fun text(k: String) = if (o.isNull(k)) "" else o.optString(k, "")
            val tag = text("tag_name")
            if (tag.isEmpty()) continue
            val assets = ArrayList<Asset>()
            val list = o.optJSONArray("assets")
            if (list != null) for (j in 0 until list.length()) {
                val a = list.optJSONObject(j) ?: continue
                val name = if (a.isNull("name")) "" else a.optString("name", "")
                val url = if (a.isNull("browser_download_url")) "" else a.optString("browser_download_url", "")
                if (name.isNotEmpty() && url.isNotEmpty()) assets.add(Asset(name, url, a.optLong("size", 0L)))
            }
            out.add(Release(tag, text("body"), text("html_url"), o.optBoolean("prerelease", false), assets))
        }
        return out
    }

    /** The newest release newer than [current]; pre-releases count only when [prereleases] is set. Null when this is the newest. */
    fun pick(list: List<Release>, current: String, prereleases: Boolean): Offer? {
        var best: Release? = null
        for (r in list) {
            if (r.prerelease && !prereleases) continue
            if (parseVersion(r.tag) == null || compare(r.tag, current) <= 0) continue
            if (best == null || compare(r.tag, best.tag) > 0) best = r
        }
        val b = best ?: return null
        val version = parseVersion(b.tag)!!.joinToString(".")
        return Offer(b, version, b.assets.firstOrNull { it.name == APK_NAME }, b.assets.firstOrNull { it.name == SUMS_NAME })
    }

    /** The hash a SHA256SUMS file ("<64 hex>  <name>" lines, as sha256sum prints them) lists for [name]; "" when it does not. */
    fun checksumFor(sums: String, name: String): String {
        for (raw in sums.split('\n')) {
            val line = raw.trimEnd('\r', ' ')
            if (line.length < 66) continue
            var i = 0
            while (i < line.length && (line[i] in '0'..'9' || line[i] in 'a'..'f' || line[i] in 'A'..'F')) i++
            if (i != 64) continue
            var j = i
            while (j < line.length && (line[j] == ' ' || line[j] == '\t')) j++
            if (j == i) continue
            if (j < line.length && line[j] == '*') j++     // the binary-mode mark
            if (line.substring(j) != name) continue
            return line.substring(0, 64).lowercase()
        }
        return ""
    }

    fun hex(bytes: ByteArray): String {
        val sb = StringBuilder(bytes.size * 2)
        for (b in bytes) { val v = b.toInt() and 0xff; sb.append("0123456789abcdef"[v shr 4]).append("0123456789abcdef"[v and 15]) }
        return sb.toString()
    }

    fun sha256(file: File): String {
        val md = MessageDigest.getInstance("SHA-256")
        file.inputStream().use { s -> val buf = ByteArray(1 shl 16); while (true) { val n = s.read(buf); if (n < 0) break; md.update(buf, 0, n) } }
        return hex(md.digest())
    }

    /** Only GitHub's own addresses are trusted for the program and its checksums. */
    fun fromGithub(url: String): Boolean {
        val u = try { java.net.URI(url) } catch (_: Exception) { return false }
        val h = (u.host ?: return false).lowercase()
        return u.scheme == "https" && (h == "github.com" || h.endsWith(".github.com") || h.endsWith(".githubusercontent.com"))
    }

    /** What the release's notes say, as plain lines for the dialog: no heading marks or bullets, and only a short run of text. */
    fun plainNotes(md: String): String {
        val out = StringBuilder(); var lines = 0
        for (raw in md.split('\n')) {
            if (lines >= 8 || out.length >= 600) break
            var line = raw.trimEnd('\r', ' ').trimStart('#', ' ', '*', '-').replace("*", "").replace("`", "")
            if (line.isEmpty()) continue
            if (line.length > 110) line = line.substring(0, 107) + "..."
            if (out.isNotEmpty()) out.append('\n')
            out.append(line); lines++
        }
        return out.toString()
    }
}
