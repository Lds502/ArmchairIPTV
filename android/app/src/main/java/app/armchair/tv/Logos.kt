package app.armchair.tv

import android.net.Uri
import java.io.File

/**
 * Channel logos from a folder: a picture named like the channel (BBC One.png) is used in place of the playlist's own logo, or only
 * where the playlist has none, as Settings > Channels says. The same lookup as the desktop app's.
 */
class LogoFolder {
    private var fuzzy = false
    private var first = false
    private var seen: Pair<String, Long>? = null
    private var index = HashMap<String, File>()
    private var stems: List<Pair<String, File>> = emptyList()
    private val cache = HashMap<String, File?>()

    val active: Boolean get() = index.isNotEmpty()

    fun configure(folder: File?, fuzzy: Boolean, first: Boolean) {
        this.fuzzy = fuzzy; this.first = first
        val stamp = (folder?.path ?: "") to newest(folder)
        if (stamp != seen) { seen = stamp; scan(folder) }
        cache.clear()
    }

    /** The newest change to the folder or any folder under it (adding a file touches only its own folder). */
    private fun newest(folder: File?): Long {
        if (folder == null) return 0L
        var t = 0L
        try { folder.walkTopDown().onEnter { !it.name.startsWith(".") }.filter { it.isDirectory }.forEach { t = maxOf(t, it.lastModified()) } } catch (_: Exception) {}
        return t
    }

    private fun scan(folder: File?) {
        index = HashMap(); stems = emptyList()
        if (folder == null) return
        try {
            // the folder itself first, then deeper ones, so a file at the top wins over the same name in a subfolder
            val files = folder.walkTopDown().onEnter { !it.name.startsWith(".") }.filter { it.isFile && it.extension.lowercase() in IMAGES }
                .sortedWith(compareBy({ it.path.count { c -> c == File.separatorChar } }, { it.path })).toList()
            for (f in files) index.putIfAbsent(norm(f.nameWithoutExtension), f)
            // bbc-one-uk.png also answers to "BBC One", after every full name so those win
            for (f in files) COUNTRY_TAIL.find(f.nameWithoutExtension)?.let { index.putIfAbsent(norm(f.nameWithoutExtension.substring(0, it.range.first)), f) }
        } catch (_: Exception) {}
        stems = index.entries.filter { it.key.length >= 4 }.sortedByDescending { it.key.length }.map { it.key to it.value }
    }

    fun find(name: String): File? {
        if (index.isEmpty() || name.isEmpty()) return null
        if (cache.containsKey(name)) return cache[name]
        val got = lookup(name)
        if (cache.size > 20000) cache.clear()
        cache[name] = got
        return got
    }

    private fun lookup(name: String): File? {
        index[norm(name)]?.let { return it }
        if (!fuzzy) return null
        val tidy = QUALITY.replace(name, "")
        val tidy2 = MARK.replaceFirst(tidy, "")
        val cands = ArrayList<String>()
        for (c in listOf(name, tidy, tidy2)) for (v in listOf(c) + numberVariants(c)) if (v !in cands) cands.add(v)
        for (c in cands) index[norm(c)]?.let { return it }
        for (c in cands) { val n = norm(c); for ((stem, f) in stems) if (stem in n) return f }   // the longest file name that the channel name holds
        return null
    }

    /** The name with single-digit numbers spelled out, and spelled-out ones as digits: "BBC 1" is also "BBC One". */
    private fun numberVariants(name: String): List<String> {
        val out = ArrayList<String>()
        val words = Regex("\\b([0-9])\\b").replace(name) { NUMS[it.groupValues[1].toInt()] }
        if (words != name) out.add(words)
        val digits = Regex("\\b(" + NUMS.drop(1).joinToString("|") + ")\\b", RegexOption.IGNORE_CASE).replace(name) { NUMS.indexOf(it.groupValues[1].lowercase()).toString() }
        if (digits != name) out.add(digits)
        return out
    }

    /** The logo to show: from the folder or from the playlist, first choice first. */
    fun pick(name: String, playlistLogo: String?): String? {
        val url = find(name)?.let { Uri.fromFile(it).toString() }
        return if (first) url ?: playlistLogo else playlistLogo ?: url
    }

    companion object {
        private val COUNTRY_TAIL = Regex("[-_ .](?:uk|us|ca|au|nz|ie|de|fr|es|it|nl|be|at|ch|pt|pl|se|no|dk|fi|gr|tr|ru|in|za|mx|br|ar)\$", RegexOption.IGNORE_CASE)
        private val NUMS = listOf("zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine")
        private val IMAGES = setOf("png", "jpg", "jpeg", "webp", "gif")
        private val QUALITY = Regex("(?:[\\s|\\-\\[(]+(?:UHD|FHD|HD|SD|4K|8K|RAW|HEVC|H\\.?265|50\\s?FPS|60\\s?FPS|HDR|MULTI)[\\])]?)+\\s*\$", RegexOption.IGNORE_CASE)
        private val MARK = Regex("^\\s*(?:[\\[(|]\\s*\\w{2,4}\\s*[\\])|]|\\w{2,4}\\s*[:|])\\s*")
        fun norm(s: String): String = s.lowercase().filter { it.isLetterOrDigit() }
    }
}
