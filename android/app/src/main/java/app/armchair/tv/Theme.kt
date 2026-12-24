package app.armchair.tv

import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

/** The desktop app's colours. Every value reads Compose state, so changing the theme repaints the app. */
object Th {
    var themeId by mutableStateOf("rose")
    var accentId by mutableStateOf("theme")
    var cornerId by mutableStateOf("soft")
    var posterId by mutableStateOf("large")
    var motionOn by mutableStateOf(true)
    /** Animations "On" (everything moves); false with "Light" (short fades only: no sliding panels, scrolling titles or scaling) or "Off". */
    var motionFull by mutableStateOf(true)
    /** A small box: animations start off there (Settings > Appearance > Animations). */
    var lowEnd = false
    /** Settings > Appearance > Interface transparency: 0..0.6, how much of the player's menus and shading lets the picture through. */
    var trans by mutableStateOf(0f)
    /** A colour made see-through by the setting. */
    fun veil(c: Color): Color = c.copy(alpha = c.alpha * (1f - trans))
    var fontId by mutableStateOf("default")
    /** Noto Sans from res/font, when the files are there. */
    var bundled: androidx.compose.ui.text.font.FontFamily? = null
    /** ★ ◆ ▾ ▸ and friends: the bundled text font lacks them, and the system's stand-ins vary (diamonds, boxes). */
    val symbols: androidx.compose.ui.text.font.FontFamily by lazy { androidx.compose.ui.text.font.FontFamily(androidx.compose.ui.text.font.Font(R.font.symbols)) }
    val fontFamily: androidx.compose.ui.text.font.FontFamily get() = when (fontId) {
        "sans" -> androidx.compose.ui.text.font.FontFamily.SansSerif
        "serif" -> androidx.compose.ui.text.font.FontFamily.Serif
        "mono" -> androidx.compose.ui.text.font.FontFamily.Monospace
        "casual" -> androidx.compose.ui.text.font.FontFamily.Cursive
        else -> bundled ?: androidx.compose.ui.text.font.FontFamily.Default
    }
    var styleId by mutableStateOf("classic")
    var sideId by mutableStateOf("left")
    var menuId by mutableStateOf("normal")
    var previewId by mutableStateOf("auto")
    var infoId by mutableStateOf("medium")
    var listRowId by mutableStateOf("normal")
    var listTextId by mutableStateOf("normal")
    var listWidthId by mutableStateOf("normal")
    /** The touch interface (phones and tablets) instead of the remote one; set at start-up from the device and Settings > System > Interface. */
    var touch by mutableStateOf(false)
    /** Settings > System > Touch size, as a multiplier on the touch layout's unit. */
    var touchScale by mutableStateOf(1f)
    /** The device calls itself a TV (or a box with a leanback launcher): what "Automatic" goes by. */
    var tvDevice = true
    var customOn by mutableStateOf(false)
    var cbg by mutableStateOf("#121214")
    var ctext by mutableStateOf("#ececf0")
    var csurface by mutableStateOf("auto")
    var caccent by mutableStateOf("#4c8dff")
    private val custom by derivedStateOf {
        /** A colour is a hex code, or "@rose" meaning "that theme's own colour", which is what a fresh custom theme holds. */
        fun src(v: String, pick: (Pal) -> Color): Color =
            if (v.startsWith("@")) pick(refine(THEMES.firstOrNull { it.id == v.drop(1) } ?: THEMES.first())) else parseColor(v)
        val bg = src(cbg) { it.bg }; val tx = src(ctext) { it.text }
        fun mix(a: Color, b: Color, f: Float) = androidx.compose.ui.graphics.lerp(a, b, f)
        val sf = if (csurface == "auto") mix(bg, tx, 0.09f) else src(csurface) { it.surface }
        val ac = src(caccent) { it.accent }
        Pal("custom", "Custom", bg, mix(bg, Color.Black, 0.35f), tx, mix(tx, bg, 0.2f), mix(tx, bg, 0.45f), mix(tx, bg, 0.62f),
            mix(bg, tx, 0.17f), mix(bg, tx, 0.05f), mix(bg, tx, 0.03f), mix(bg, tx, 0.11f), sf, mix(bg, tx, 0.04f), ac, ac,
            bg.copy(alpha = 0.95f), Color(0xFFFF8A80))
    }
    /** A built-in theme as the desktop app draws it: its colours are refined at run time (see [refine]). */
    var shadeId by mutableStateOf("std")
    private val refined by derivedStateOf {
        val base = refine(THEMES.firstOrNull { it.id == themeId } ?: THEMES.first())
        if (themeId == "contrast") base else shade(base, shadeId)
    }
    private val pal: Pal get() = if (customOn) custom else refined
    val side get() = if (styleId == "custom") sideId else "left"
    val menuScale get() = if (styleId != "custom") 1f else when (menuId) { "xsmall" -> 0.66f; "small" -> 0.82f; "large" -> 1.3f; else -> 1f }
    val previewFrac get() = if (styleId == "cinema") 0.5f else if (styleId != "custom" && styleId != "classic") 0.34f else if (styleId == "classic") 0.34f else when (previewId) { "small" -> 0.24f; "medium" -> 0.34f; "large" -> 0.44f; "huge" -> 0.55f; else -> 0.34f }
    val infoFrac get() = when (infoId) { "off" -> 0.04f; "small" -> 0.28f; "medium" -> 0.42f; else -> 0.56f }
    val bg get() = pal.bg
    val bgAlt get() = pal.bgAlt
    val text get() = pal.text
    val text2 get() = pal.text2
    val muted get() = pal.muted
    val faint get() = pal.faint
    val line get() = pal.line
    val cell get() = pal.cell
    val cellLo get() = pal.cellLo
    val cellHi get() = pal.cellHi
    val surface get() = pal.surface
    val field get() = pal.field
    val accent get() = pal.accent
    val sel get() = pal.sel
    val warn get() = pal.warn
    val star = Color(0xFFFFD24C)
    // what is drawn over video is the same in every theme
    val hvText = Color(0xFFF2F2F5)
    val hvText2 = Color(0xFFD0D0D8)
    val hvMuted = Color(0xFFA4A4B0)
    val popup get() = veil(pal.popup)
    /** Corner scale: sharp / rounded / extra round. */
    val cr get() = when (cornerId) { "sharp" -> 0.15f; "round" -> 1.6f; else -> 1f }
    /** The movie list: a row's height in font sizes, the title size, and how much of the width the list takes. */
    val listRowH get() = when (listRowId) { "xsmall" -> 3.2f; "small" -> 4.2f; "large" -> 6.8f; "huge" -> 8.4f; else -> 5.4f }
    val listTextK get() = when (listTextId) { "small" -> 0.85f; "large" -> 1.2f; "huge" -> 1.45f; else -> 1f }
    val listFrac get() = when (listWidthId) { "narrow" -> 0.34f; "wide" -> 0.6f; "full" -> 1f; else -> 0.44f }
    val posterW get() = 0.92f * when (posterId) { "xsmall" -> 5.4f; "small" -> 6.8f; "large" -> 10.6f; "huge" -> 13.2f; else -> 8.4f }   // every size 8% under what it was

    fun load(s: Store) { touchScale = when (s.pref("touchsize", "normal")) { "small" -> 0.9f; "large" -> 1.12f; "larger" -> 1.25f; else -> 1f }; touch = when (s.pref("interface", "auto")) { "touch" -> true; "tv" -> false; else -> !tvDevice }; themeId = s.pref("theme", "rose"); shadeId = s.pref("themeshade", "std"); accentId = s.pref("accent", "theme"); cornerId = s.pref("corners", "soft"); posterId = s.pref("poster", "large")
        s.pref("motion", if (lowEnd) "light" else "on").let { mo -> motionOn = mo != "off"; motionFull = mo == "on" }; trans = ((s.pref("uitrans", "0").toFloatOrNull() ?: 0f) / 100f).coerceIn(0f, 0.6f); fontId = s.pref("font", "default")
        styleId = s.pref("layoutstyle", "classic"); sideId = s.pref("previewside", "left"); menuId = s.pref("menu", "normal"); previewId = s.pref("previewsize", "auto"); infoId = "medium"      // fixed: the details area is always Normal
        listRowId = s.pref("listrows", "normal"); listTextId = s.pref("listtext", "normal"); listWidthId = s.pref("listwidth", "normal")
        customOn = s.pref("usecustom", "off") == "on"; cbg = s.pref("cbg", "#121214"); ctext = s.pref("ctext", "#ececf0")
        csurface = s.pref("csurface", "auto"); caccent = s.pref("caccent", "#4c8dff") }
}

private class Hsl(val h: Float, val s: Float, val l: Float)
private fun toHsl(c: Color): Hsl {
    val mx = maxOf(c.red, c.green, c.blue); val mn = minOf(c.red, c.green, c.blue)
    val l = (mx + mn) / 2f; val d = mx - mn
    if (d == 0f) return Hsl(0f, 0f, l)
    val s = d / (1f - Math.abs(2f * l - 1f))
    val h = when (mx) { c.red -> ((c.green - c.blue) / d + (if (c.green < c.blue) 6f else 0f)); c.green -> (c.blue - c.red) / d + 2f; else -> (c.red - c.green) / d + 4f } * 60f
    return Hsl(h, s, l)
}
private fun hslColor(h: Float, s: Float, l: Float, a: Float = 1f) = Color.hsl(h, s.coerceIn(0f, 1f), l.coerceIn(0f, 1f), a)
private fun mixc(a: Color, b: Color, t: Float) = Color(a.red + (b.red - a.red) * t, a.green + (b.green - a.green) * t, a.blue + (b.blue - a.blue) * t, 1f)

/** The same adjustments the desktop app makes to every built-in theme, so the two look alike. High contrast is left as it is. */
private fun refine(p: Pal): Pal {
    if (p.id == "contrast") return p
    val bg0 = toHsl(p.bg); val tx0 = toHsl(p.text); val ac0 = toHsl(p.accent)
    val dark = bg0.l < 0.5f
    val x = p.exact
    val bg = if (dark && !x) hslColor(bg0.h, bg0.s, bg0.l * 0.72f) else p.bg
    val tx = if (x) p.text else hslColor(tx0.h, tx0.s * 0.9f, if (dark) 0.95f else 0.1f)
    val ac = if (x) p.accent else {
        val l = if (dark) ac0.l.coerceIn(0.58f, 0.7f) else ac0.l.coerceIn(0.3f, 0.45f)
        hslColor(ac0.h, maxOf(ac0.s, 0.62f), l)
    }
    val k = if (dark) 1f else 0.65f
    val edge = if (dark) Color.Black else Color.White
    val bgAlt = if (dark) mixc(bg, Color.Black, 0.3f) else mixc(bg, tx, 0.05f)
    val su = if (x && p.surface != p.bg) p.surface else null
    return Pal(p.id, p.name, bg, bgAlt, tx, mixc(bg, tx, 0.8f), mixc(bg, tx, 0.62f), mixc(bg, tx, 0.4f),
        if (su != null) mixc(su, tx, 0.2f) else mixc(bg, tx, 0.24f * k),
        if (su != null) mixc(bg, su, 0.7f) else mixc(bg, tx, 0.085f * k),
        if (su != null) mixc(bg, su, 0.5f) else mixc(bg, tx, 0.06f * k),
        if (su != null) mixc(su, tx, 0.12f) else mixc(bg, tx, 0.18f * k),
        su ?: mixc(bg, tx, 0.12f * k), mixc(bg, edge, 0.35f), ac, tx,
        bg.copy(alpha = 0.95f), if (dark) Color(0xFFFF8A80) else Color(0xFFC62828))
}

/** Settings > Appearance > Theme variant: the same theme darker, lighter, or in its light / dark version, worked out from its own tint and accent. */
private fun shade(t: Pal, mode: String): Pal {
    if (mode == "std") return t
    val bg0 = toHsl(t.bg); val ac0 = toHsl(t.accent)
    val dark = bg0.l < 0.5f
    val h = if (bg0.s > 0.04f) bg0.h else ac0.h
    val s = bg0.s.coerceIn(0.12f, 0.5f)
    val acs = maxOf(ac0.s, 0.62f)
    val l = bg0.l
    fun make(bg: Color, tx: Color, ac: Color, su: Color?) = refine(Pal(t.id, t.name, bg, bg, tx, tx, tx, tx, tx, bg, bg, bg, su ?: bg, bg, ac, tx, bg, ac, exact = true))
    return when (mode) {
        "darker" -> make(hslColor(bg0.h, bg0.s, if (dark) l * 0.5f else l * 0.84f), t.text, t.accent, null)
        "lighter" -> make(hslColor(bg0.h, bg0.s, if (dark) minOf(0.3f, l * 1.8f + 0.05f) else l + (1f - l) * 0.6f), t.text, t.accent, null)
        "day" -> make(hslColor(h, s * 0.9f, 0.945f), hslColor(h, 0.3f, 0.12f), hslColor(ac0.h, acs, ac0.l.coerceIn(0.3f, 0.45f)), hslColor(h, s * 0.9f, 0.88f))
        "night" -> make(hslColor(h, s * 0.8f, 0.075f), hslColor(h, 0.25f, 0.94f), hslColor(ac0.h, acs, ac0.l.coerceIn(0.58f, 0.7f)), hslColor(h, s * 0.8f, 0.16f))
        else -> t
    }
}

fun parseColor(h: String): Color = Color(0xFF000000L or h.removePrefix("#").toLong(16))

val ACCENTS = listOf("theme" to "Theme's own", "#4c8dff" to "Blue", "#8b5cf6" to "Purple", "#20b2aa" to "Teal", "#22c55e" to "Green",
    "#ff9f43" to "Orange", "#ff5c8a" to "Pink", "#ff5252" to "Red", "#f5b82e" to "Gold", "#5b6cff" to "Indigo", "#2fd3a0" to "Mint")
val CORNERS = listOf("sharp" to "Sharp", "soft" to "Rounded", "round" to "Extra round")
val POSTERS = listOf("xsmall" to "Extra small", "small" to "Small", "normal" to "Normal", "large" to "Large", "huge" to "Huge")

/** The desktop app's unit: the window height divided by 48. Everything is sized in multiples of it. */
val LocalFs = compositionLocalOf { 22.dp }

@Composable
fun fd(k: Float): Dp = LocalFs.current * k

@Composable
fun fsp(k: Float): TextUnit = with(LocalDensity.current) { (LocalFs.current * k).toSp() }

@Composable
fun WithFs(scaled: Boolean = true, content: @Composable () -> Unit) {
    BoxWithConstraints(Modifier.fillMaxSize()) {
        // (the menu size only changes under the Custom layout style, as on the desktop; every screen follows it)
        // whole pixels, rounded like the desktop app (height / 48, then to the nearest pixel), so every row and gap comes out the same size
        val d = LocalDensity.current
        // on a touch screen the unit is kept between 11.5 and 14.3 dp (times Settings > System > Touch size), whatever the window's height (a phone held sideways is short, a tablet tall)
        val px = (constraints.maxHeight / 48f * (if (scaled) Th.menuScale else 1f)).let { if (Th.touch) it.coerceIn(11.5f * d.density, 14.3f * d.density) * Th.touchScale else it }.roundToInt().coerceAtLeast(11)
        val fs = with(d) { px.toDp() }
        CompositionLocalProvider(LocalFs provides fs) { content() }
    }
}


private const val SYMBOLS = "\u2605\u2606\u25C6\u25BE\u25B8\u25B4\u2611\u2610\u25A0\u25CF\u21C5\u2713"
/** [s] with its symbols drawn from the bundled symbol font, so they look the same everywhere. */
fun sym(s: String): androidx.compose.ui.text.AnnotatedString {
    if (s.none { it in SYMBOLS }) return androidx.compose.ui.text.AnnotatedString(s)
    return androidx.compose.ui.text.buildAnnotatedString {
        for (c in s) {
            if (c in SYMBOLS) { pushStyle(androidx.compose.ui.text.SpanStyle(fontFamily = Th.symbols)); append(c); pop() } else append(c)
        }
    }
}
