@file:OptIn(androidx.compose.foundation.ExperimentalFoundationApi::class)
package app.armchair.tv

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.size
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.foundation.basicMarquee
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Fill
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.Dp
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin

/** Icons drawn on a 24-unit grid, the way the desktop app draws its own. */
@Composable
fun NavIcon(kind: String, color: Color, size: Dp) {
    Canvas(Modifier.size(size)) {
        val u = this.size.minDimension / 24f
        val st = Stroke(width = 2f * u, cap = StrokeCap.Round, join = StrokeJoin.Round)
        fun p(x: Float, y: Float) = Offset(x * u, y * u)
        fun line(x1: Float, y1: Float, x2: Float, y2: Float) =
            drawLine(color = color, start = p(x1, y1), end = p(x2, y2), strokeWidth = 2f * u, cap = StrokeCap.Round)
        fun box(x: Float, y: Float, w: Float, h: Float) =
            drawRoundRect(color = color, topLeft = p(x, y), size = Size(w * u, h * u), cornerRadius = CornerRadius(2.5f * u), style = st)
        fun tri(cx: Float, cy: Float, filled: Boolean) {
            val path = Path().apply {
                moveTo((cx - 2f) * u, (cy - 3.5f) * u); lineTo((cx - 2f) * u, (cy + 3.5f) * u)
                lineTo((cx + 4f) * u, cy * u); close()
            }
            drawPath(path = path, color = color, style = if (filled) Fill else st)
        }
        when (kind) {
            "search" -> { drawCircle(color = color, radius = 6f * u, center = p(10f, 10f), style = st); line(14.5f, 14.5f, 20f, 20f) }
            "tv" -> { box(3f, 4f, 18f, 12f); line(8f, 20f, 16f, 20f); line(12f, 16f, 12f, 20f) }
            "guide" -> { box(3f, 4f, 18f, 16f); line(3f, 10f, 21f, 10f); line(9f, 10f, 9f, 20f); line(9f, 15f, 21f, 15f) }
            "movies" -> { box(3f, 5f, 18f, 14f); tri(12f, 12f, true) }
            "shows" -> { box(8f, 3f, 13f, 11f); box(3f, 8f, 13f, 13f); tri(9f, 14.5f, true) }
            // the Settings pages (touch layout)
            "appearance" -> { drawCircle(color = color, radius = 9f * u, center = p(12f, 12f), style = st); drawArc(color = color, startAngle = 90f, sweepAngle = 180f, useCenter = true, topLeft = p(3f, 3f), size = Size(18f * u, 18f * u)) }
            "playback" -> { drawCircle(color = color, radius = 9f * u, center = p(12f, 12f), style = st); tri(12.5f, 12f, true) }
            "picture" -> {
                box(3f, 4f, 18f, 16f)
                drawPath(Path().apply { moveTo(5.5f * u, 17f * u); lineTo(10f * u, 11.5f * u); lineTo(13.5f * u, 15f * u); lineTo(15.5f * u, 13f * u); lineTo(18.5f * u, 17f * u) }, color, style = st)
                drawCircle(color = color, radius = 1.6f * u, center = p(16f, 8.5f))
            }
            "playlists" -> {
                line(9f, 6f, 20f, 6f); line(9f, 12f, 20f, 12f); line(9f, 18f, 20f, 18f)
                for (y in listOf(6f, 12f, 18f)) drawCircle(color = color, radius = 1.3f * u, center = p(4.5f, y))
            }
            "privacy" -> {
                box(5f, 11f, 14f, 10f)
                drawPath(Path().apply { moveTo(8f * u, 11f * u); lineTo(8f * u, 8f * u); cubicTo(8f * u, 3.2f * u, 16f * u, 3.2f * u, 16f * u, 8f * u); lineTo(16f * u, 11f * u) }, color, style = st)
            }
            "system" -> {
                for ((y, x) in listOf(6f to 15f, 12f to 8f, 18f to 13f)) { line(4f, y, 20f, y); drawCircle(color = color, radius = 2.4f * u, center = p(x, y)) }
            }
            "rec" -> { drawCircle(color = color, radius = 9f * u, center = p(12f, 12f), style = st); drawCircle(color = color, radius = 4.2f * u, center = p(12f, 12f)) }
            "settings" -> {
                // the desktop's gear: one outline with eight teeth, and a ring in the middle (same numbers as its canvas drawing)
                val w = 24f * u
                val gear = Path()
                var first = true
                for (t in 0 until 8) {
                    val a0 = (t * PI / 4).toFloat()
                    val pts = listOf(a0 - 0.2f to 0.34f, a0 - 0.13f to 0.47f, a0 + 0.13f to 0.47f, a0 + 0.2f to 0.34f)
                    for ((a, r) in pts) {
                        val gx = w / 2 + r * w * cos(a); val gy = w / 2 + r * w * sin(a)
                        if (first) { gear.moveTo(gx, gy); first = false } else gear.lineTo(gx, gy)
                    }
                }
                gear.close()
                val gs = Stroke(width = 0.085f * w, join = StrokeJoin.Miter)
                drawPath(gear, color, style = gs)
                drawCircle(color = color, radius = 0.15f * w, center = Offset(w / 2, w / 2), style = gs)
            }
        }
    }
}

/** The ◉ some providers put after a channel name (the system font draws it as a small dot), drawn as a ring with a dot. */
@Composable
fun CatchRing(color: Color, size: Dp) {
    Canvas(Modifier.size(size)) {
        val s = this.size.minDimension
        drawCircle(color = color, radius = s * 0.42f, center = Offset(s / 2, s / 2), style = Stroke(width = s * 0.12f))
        drawCircle(color = color, radius = s * 0.2f, center = Offset(s / 2, s / 2))
    }
}

/** A channel name with any ◉ drawn as [CatchRing]; the name shortens with "…" before the ring does. */
@Composable
fun ChannelName(name: String, color: Color, fontSize: androidx.compose.ui.unit.TextUnit, modifier: Modifier = Modifier, bold: Boolean = true, scroll: Boolean = false) {
    val dot = name.contains('◉')
    val clean = if (dot) name.replace("◉", "").trim() else name
    androidx.compose.foundation.layout.Row(modifier, verticalAlignment = Alignment.CenterVertically) {
        Text(clean, color = color, fontSize = fontSize, fontWeight = if (bold) androidx.compose.ui.text.font.FontWeight.Bold else null,
            maxLines = 1, overflow = if (scroll && Th.motionFull) androidx.compose.ui.text.style.TextOverflow.Clip else androidx.compose.ui.text.style.TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f, fill = false).then(if (scroll && Th.motionFull) Modifier.basicMarquee(iterations = Int.MAX_VALUE, initialDelayMillis = 900, delayMillis = 0, velocity = 45.dp) else Modifier))   // the chosen channel's name scrolls if it is cut off
        if (dot) {
            androidx.compose.foundation.layout.Spacer(Modifier.size(LocalFs.current * 0.3f))
            CatchRing(color, LocalFs.current * 0.85f)
        }
    }
}

@Composable
fun ComingSoon(section: String) {
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        val what = when (section) { "movies" -> "Movies are"; "shows" -> "Shows are"; else -> "Recordings are" }
        Text("$what coming to the Android version", color = Th.muted, fontSize = fsp(1.2f))
    }
}
