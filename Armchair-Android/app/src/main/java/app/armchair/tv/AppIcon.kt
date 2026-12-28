package app.armchair.tv

import android.content.ComponentName
import android.content.Context
import android.content.pm.PackageManager
import androidx.compose.ui.graphics.toArgb

/** The launcher icon and the Fire TV banner come in thirteen colours, one launcher alias each (see AndroidManifest.xml). Android cannot recolour an icon on the spot, so the change is made when the app is left. */
val ICON_COLOURS = listOf("pink", "magenta", "red", "orange", "yellow", "lime", "green", "teal", "cyan", "sky", "blue", "violet", "silver")
val ICON_OPTS: List<Pair<String, String>> = listOf("theme" to "Follow the theme") + ICON_COLOURS.map { it to it.replaceFirstChar { c -> c.uppercase() } }

/** The icon colour nearest the theme's accent, by hue (greys and whites go to silver). */
fun iconColourFor(accent: androidx.compose.ui.graphics.Color): String {
    val hsv = FloatArray(3)
    android.graphics.Color.colorToHSV(accent.toArgb(), hsv)
    val h = hsv[0]
    return when {
        hsv[1] < 0.15f -> "silver"
        h < 12f || h >= 345f -> "red"
        h < 38f -> "orange"
        h < 68f -> "yellow"
        h < 105f -> "lime"
        h < 160f -> "green"
        h < 185f -> "teal"
        h < 195f -> "cyan"
        h < 213f -> "sky"
        h < 248f -> "blue"
        h < 285f -> "violet"
        h < 320f -> "magenta"
        else -> "pink"
    }
}

/** Switches on the alias for [colour] and off the others; nothing happens when it is already the one on. */
fun applyAppIcon(ctx: Context, colour: String) {
    try {
        val want = if (colour in ICON_COLOURS) colour else "pink"
        val pm = ctx.packageManager
        fun cn(c: String) = ComponentName(ctx.packageName, "app.armchair.tv.Icon" + c.replaceFirstChar { it.uppercase() })
        fun on(c: String) = pm.getComponentEnabledSetting(cn(c)).let { it == PackageManager.COMPONENT_ENABLED_STATE_ENABLED || (it == PackageManager.COMPONENT_ENABLED_STATE_DEFAULT && c == "pink") }
        if (on(want) && ICON_COLOURS.none { it != want && on(it) }) { Dbg.d("ArmchairIcon") { "already $want" }; return }
        Dbg.d("ArmchairIcon") { "switching to $want" }
        // the new one first, so there is always a launcher entry
        pm.setComponentEnabledSetting(cn(want), PackageManager.COMPONENT_ENABLED_STATE_ENABLED, PackageManager.DONT_KILL_APP)
        for (c in ICON_COLOURS) if (c != want) pm.setComponentEnabledSetting(cn(c), PackageManager.COMPONENT_ENABLED_STATE_DISABLED, PackageManager.DONT_KILL_APP)
    } catch (e: Exception) { Dbg.d("ArmchairIcon") { "failed: $e" } }
}
