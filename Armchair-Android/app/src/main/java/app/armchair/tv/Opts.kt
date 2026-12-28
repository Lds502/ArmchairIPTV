package app.armchair.tv

import android.content.Context

val THEME_OPTS: List<Pair<String, String>> get() = THEMES.map { it.id to it.name }
val STREAM_OPTS = listOf("m3u8" to "HLS (m3u8)", "ts" to "MPEG-TS (.ts)")
val BUFFER_OPTS = listOf("5" to "5 seconds", "15" to "15 seconds", "30" to "30 seconds", "60" to "60 seconds")
val SKIP_OPTS = listOf("5" to "5 seconds", "10" to "10 seconds", "20" to "20 seconds", "30" to "30 seconds", "60" to "1 minute")
val ASPECT_OPTS = listOf("fit" to "Fit", "fill" to "Stretch to fill", "zoom" to "Zoom to fill")
val FPS_OPTS = listOf("off" to "Off", "on" to "On")
val LANGS = listOf("" to "Any", "en" to "English", "es" to "Spanish", "fr" to "French", "de" to "German", "it" to "Italian",
    "pt" to "Portuguese", "nl" to "Dutch", "pl" to "Polish", "ru" to "Russian", "ar" to "Arabic", "tr" to "Turkish")
val SLANGS = LANGS
val SUBSIZE_OPTS = listOf("50" to "50%", "75" to "75%", "100" to "100%", "125" to "125%", "150" to "150%", "200" to "200%", "250" to "250%", "300" to "300%")
val SUBCOLOUR_OPTS = listOf("white" to "White", "yellow" to "Yellow", "green" to "Green", "cyan" to "Cyan")
val SUBCOLOUR_HEX = mapOf("white" to 0xFFFFFFFF.toInt(), "yellow" to 0xFFFFFF00.toInt(), "green" to 0xFF00FF00.toInt(), "cyan" to 0xFF00FFFF.toInt())
val SORTBY_OPTS = listOf("playlist" to "In the provider's order", "name" to "A to Z")
/** With channel groups on there is a third order: the groups with the most in them first. */
val SORTBY_GROUPED_OPTS = SORTBY_OPTS + ("size" to "Biggest groups first")
val SHIFT_OPTS = listOf("0" to "No change", "-120" to "2 hours earlier", "-90" to "1½ hours earlier", "-60" to "1 hour earlier", "-30" to "30 minutes earlier",
    "30" to "30 minutes later", "60" to "1 hour later", "90" to "1½ hours later", "120" to "2 hours later")
val UA_OPTS = listOf("default" to "App default", "vlc" to "VLC", "tivimate" to "TiviMate", "kodi" to "Kodi", "chrome" to "Chrome", "firefox" to "Firefox")
val UA_STRINGS = mapOf(
    "default" to "",
    "vlc" to "VLC/3.0.20 LibVLC/3.0.20",
    "tivimate" to "TiviMate/5.1.6 (Android 12)",
    "kodi" to "Kodi/21.0 (Linux; Android 12) App_Bitness/64",
    "chrome" to "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0 Safari/537.36",
    "firefox" to "Mozilla/5.0 (X11; Linux x86_64; rv:130.0) Gecko/20100101 Firefox/130.0",
)
val MENU_OPTS = listOf("xsmall" to "Extra small", "small" to "Small", "normal" to "Normal", "large" to "Large")
val PREVIEW_OPTS = listOf("auto" to "Normal", "small" to "Small", "medium" to "Medium", "large" to "Large", "huge" to "Huge")
val INFO_OPTS = listOf("full" to "Large", "medium" to "Normal", "small" to "Small", "off" to "Hidden: posters only")
val MOTION_OPTS = listOf("on" to "On", "light" to "Light", "off" to "Off")
val ONOFF = listOf("on" to "On", "off" to "Off")
val ROWTITLES_OPTS = listOf("auto" to "Automatic", "all" to "On every row", "selected" to "Chosen row only")
val GUIDESPAN_OPTS = listOf("auto" to "Automatic", "short" to "1.5 hours", "long" to "2.5 hours")
val GUIDELITE_OPTS = listOf("auto" to "Automatic", "on" to "On", "off" to "Off")
val ROWLIST_OPTS = listOf("auto" to "Automatic", "views" to "Android views", "compose" to "Compose")
val VODGROUP_OPTS = listOf("provider" to "Provider's order", "az" to "A to Z")
val BACK_OPTS = listOf("once" to "Exits", "twice" to "Press twice to exit", "off" to "Does nothing")
val BACKPLAY_OPTS = listOf("full" to "Returns to full screen", "same" to "Same as above")
val HUD_OPTS = listOf("3" to "3 seconds", "4" to "4 seconds", "5" to "5 seconds", "8" to "8 seconds", "10" to "10 seconds", "15" to "15 seconds")
val HIST_OPTS = listOf("0" to "At once", "2" to "2 seconds", "5" to "5 seconds", "10" to "10 seconds", "30" to "30 seconds")
val SKIPSTEP_OPTS = listOf("5" to "5 seconds", "10" to "10 seconds", "15" to "15 seconds", "30" to "30 seconds", "60" to "1 minute",
    "120" to "2 minutes", "300" to "5 minutes", "600" to "10 minutes")
val C_BG = listOf("#000000" to "Black", "#121214" to "Charcoal", "#2b2b30" to "Grey", "#1e2430" to "Slate", "#0d1220" to "Navy",
    "#0a1a2f" to "Deep blue", "#0f1f17" to "Forest", "#1a1226" to "Plum", "#230f16" to "Wine", "#1d1410" to "Brown",
    "#ffffff" to "White", "#f4eee0" to "Cream", "#e9ebef" to "Light grey", "#e8f1fb" to "Pale blue",
    "#0b0b0d" to "Near black", "#17181c" to "Ink", "#1a1d23" to "Gunmetal", "#14213d" to "Midnight", "#102a43" to "Ocean", "#0f2d2a" to "Deep teal", "#1b2e22" to "Pine", "#2a0f1a" to "Burgundy", "#2a1733" to "Aubergine", "#2b2118" to "Espresso", "#fff7e6" to "Ivory", "#fdf2f8" to "Blush", "#eef6ee" to "Mist green", "#f1f5f9" to "Fog")
val C_TEXT = listOf("#ffffff" to "White", "#ececf0" to "Soft white", "#f5ecd8" to "Warm white", "#c8c8d0" to "Light grey",
    "#ffe600" to "Yellow", "#1a1a1f" to "Near black", "#3b3224" to "Dark brown", "#000000" to "Black",
    "#e6edf3" to "Cool white", "#cfe3ff" to "Ice", "#ffd9e8" to "Pink tint", "#c9f2e1" to "Mint tint", "#ffb74d" to "Amber", "#00e5ff" to "Cyan", "#9fe870" to "Lime", "#0f172a" to "Ink", "#2b2b30" to "Charcoal")
val C_SURFACE = listOf("auto" to "Automatic", "#1c1c20" to "Charcoal", "#26262b" to "Graphite", "#243049" to "Blue-grey",
    "#1f2e25" to "Moss", "#2c1a1e" to "Wine", "#252036" to "Plum", "#3a3a42" to "Light slate", "#dfe2e9" to "Pale grey", "#e4dac4" to "Parchment",
    "#2b2b36" to "Dusk", "#33303d" to "Heather", "#1d3a34" to "Deep teal", "#3a2a2f" to "Rosewood", "#30363f" to "Steel", "#40342a" to "Umber", "#e8e0f0" to "Lavender mist", "#d8e8dc" to "Sage", "#f2e6d8" to "Sand")
val C_ACCENT = listOf("#4c8dff" to "Blue", "#00c2ff" to "Sky", "#20b2aa" to "Teal", "#2fd3a0" to "Mint", "#22c55e" to "Green",
    "#a3e635" to "Lime", "#f5b82e" to "Gold", "#ff9f43" to "Orange", "#ff5252" to "Red", "#ff5c8a" to "Pink",
    "#d946ef" to "Magenta", "#8b5cf6" to "Purple", "#5b6cff" to "Indigo", "#ffffff" to "White",
    "#ff7a45" to "Tangerine", "#f43f5e" to "Crimson", "#ec4899" to "Hot pink", "#fb7185" to "Coral", "#06b6d4" to "Cyan", "#14b8a6" to "Turquoise", "#84cc16" to "Chartreuse", "#eab308" to "Amber", "#facc15" to "Yellow", "#c084fc" to "Lavender", "#7c3aed" to "Violet", "#3b82f6" to "Azure", "#94a3b8" to "Slate")
val FONT_OPTS get() = listOf("default" to "Default", "sans" to "System sans-serif (Roboto)", "serif" to "Serif", "mono" to "Monospace", "casual" to "Casual")
val NAVVOL_OPTS = listOf("soft" to "Soft", "normal" to "Normal", "loud" to "Loud")
val HISTRANGE_OPTS = listOf("3600" to "the last hour", "10800" to "the last 3 hours", "86400" to "the last day", "432000" to "the last 5 days", "0" to "all of it")
val GROUPBY_OPTS = listOf("off" to "One long list", "country" to "By country", "content" to "By content")
val GROUPORDER_OPTS = listOf("az" to "A to Z", "provider" to "In the provider's order", "size" to "Most groups first")
val STYLE_OPTS = listOf("classic" to "Classic", "cinema" to "Cinema", "list" to "Channel list", "guide" to "Guide only", "custom" to "Custom")
val SIDE_OPTS = listOf("left" to "Left", "right" to "Right")
val LISTROW_OPTS = listOf("xsmall" to "Extra small", "small" to "Small", "normal" to "Normal", "large" to "Large", "huge" to "Huge")
val LISTTEXT_OPTS = listOf("small" to "Small", "normal" to "Normal", "large" to "Large", "huge" to "Huge")
val LISTWIDTH_OPTS = listOf("narrow" to "Narrow", "normal" to "Normal", "wide" to "Wide", "full" to "Full width: no details")
val VODVIEW_OPTS = listOf("posters" to "Posters", "list" to "List with artwork")
val LOGOPRIO_OPTS = listOf("playlist" to "The playlist first", "folder" to "The logos folder first")
val UITRANS_OPTS = listOf("0" to "Off", "10" to "10%", "20" to "20%", "30" to "30%", "40" to "40%", "50" to "50%", "60" to "60%")
val ADECODER_OPTS = listOf("auto" to "Auto (the TV's decoder first)", "software" to "Prefer software (FFmpeg)")
val VIEW_OPTS = listOf("auto" to "Automatic", "texture" to "Always fill (texture)", "surface" to "Direct")
/** Whether the full-screen picture is drawn on a texture view. A texture view always fills the space it is given and can be grown, shrunk and clipped like any
 *  other view; a direct surface cannot on every device (a PC running Android x86 left it the size of the preview tile, in the corner). So everything that can
 *  afford it uses the texture view. Small boxes keep the direct surface (the profile showed the texture view is more than a Fire Stick HD can redraw), and so
 *  does "Match refresh rate", which can only be asked of a surface. */
fun fullScreenTexture(ui: String, lowEnd: Boolean, matchRate: Boolean, phone: Boolean = false): Boolean = when (ui) {
    "texture" -> true
    "surface" -> false
    // a phone or tablet has no preview tile to share the view with, and a direct surface plays more smoothly there (the texture view's pictures wait on the interface's own frames)
    else -> !lowEnd && !matchRate && !phone
}
val DECODER_OPTS = listOf("auto" to "Auto (hardware first)", "software" to "Prefer software")
val NORMALISE_OPTS = listOf("off" to "Off", "gentle" to "Gentle", "loudness" to "Medium", "strong" to "Strong (night mode)")
val PASSTHROUGH_OPTS = listOf("off" to "Off (decode here)", "ac3dts" to "On (receiver decodes)")
val REWIND_OPTS = listOf("off" to "Off", "5" to "5 minutes", "10" to "10 minutes", "30" to "30 minutes", "60" to "1 hour")

private val LEGACY_CLEAN = setOf("off", "country", "quality", "both")      // what the old built-in channel-name choice stored: nothing of it applies now
/** Your own entries ("AMZ", "NF, EN -"), as typed: split on commas and new lines. */
fun parsePrefixes(text: String): List<String> =
    if (text.trim() in LEGACY_CLEAN) emptyList() else text.split(',', '\n').map { it.trim() }.filter { it.isNotEmpty() }
private const val TAIL = "(?:\\s*[\\])|]\\s*[:\\-\u2013\u00bb|]?\\s*|\\s*[:|\u00bb]\\s*|\\s+[-\u2013]\\s+|\\s+)"
private const val HEAD = "(?:\\s*[\\[(|]\\s*|\\s*[:\\-\u2013\u00bb|]\\s*|\\s+[-\u2013]\\s+|\\s+)"
private class Entry(val start: Regex?, val end: Regex?)
private val entryRx = HashMap<String, Entry>()
private fun entryRegex(e: String): Entry = entryRx.getOrPut(e) {
    if (e.startsWith("re:", ignoreCase = true)) Entry(try { Regex(e.substring(3), RegexOption.IGNORE_CASE) } catch (_: Exception) { null }, null)
    else {
        val word = e.last().isLetterOrDigit()
        Entry(Regex("^\\s*[\\[(|]?\\s*" + Regex.escape(e) + (if (word) TAIL else "\\s*"), RegexOption.IGNORE_CASE),
            Regex((if (e.first().isLetterOrDigit()) HEAD else "\\s*") + Regex.escape(e) + "\\s*[\\])|]?\\s*\$", RegexOption.IGNORE_CASE))
    }
}
/** A name with your entries taken off its start or end ("re:" entries are your own pattern). A name that would come out empty is left as it was. */
fun cleanWith(name: String, entries: List<String>): String {
    var out = name
    for (e in entries) {
        val en = entryRegex(e); val start = en.start ?: continue
        if (en.end == null) { val t = start.replace(out, "").trim(); if (t.isNotEmpty()) out = t; continue }
        for (rx in listOf(start, en.end)) { val t = rx.replaceFirst(out, ""); if (t != out && t.isNotBlank()) { out = t.trim(); break } }
    }
    return out.trim().ifEmpty { name }
}

val EPGDAYS_OPTS = listOf("0" to "6 hours", "1" to "1 day", "2" to "2 days", "3" to "3 days", "5" to "5 days", "7" to "7 days")
val SUBPOS_OPTS = listOf("low" to "Low", "mid" to "Middle", "high" to "High", "higher" to "Higher")

/** A udp:// or rtp:// address sent through a udpxy proxy on the network (host:port); anything else as it was. */
fun udpProxyUrl(url: String, proxy: String): String {
    val p = proxy.trim().substringAfter("://").trim('/')
    val m = Regex("^(udp|rtp)://@?(.+)$", RegexOption.IGNORE_CASE).find(url)
    return if (p.isEmpty() || m == null) url else "http://$p/${m.groupValues[1].lowercase()}/${m.groupValues[2]}"
}

private var lowEndCached: Boolean? = null
/** A box with little memory or an old system (a Fire Stick, say): the extras that cost it speed start switched off. */
fun deviceLowEnd(ctx: Context): Boolean = lowEndCached ?: try {
    val am = ctx.getSystemService(Context.ACTIVITY_SERVICE) as android.app.ActivityManager
    val mi = android.app.ActivityManager.MemoryInfo().also { am.getMemoryInfo(it) }
    am.isLowRamDevice || mi.totalMem < 1_700_000_000L || android.os.Build.VERSION.SDK_INT <= 22
} catch (_: Exception) { false }.also { lowEndCached = it }

val SHADE_OPTS = listOf("std" to "Standard", "darker" to "Darker", "lighter" to "Lighter", "day" to "Light version", "night" to "Dark version")
val TRAILER_OPTS = listOf("on" to "On (provider's, else a YouTube search)", "provider" to "Provider's only", "off" to "Off")
val RECRATING_OPTS = listOf("0" to "Any", "6" to "6 and up", "7" to "7 and up", "8" to "8 and up")
val IFACE_OPTS = listOf("auto" to "Automatic", "tv" to "TV and remote", "touch" to "Phone or tablet (touch)")
val TOUCHSIZE_OPTS = listOf("small" to "Small", "normal" to "Normal", "large" to "Large", "larger" to "Larger")
