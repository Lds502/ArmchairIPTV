package app.armchair.tv

import androidx.compose.animation.core.*
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp

/** The same colour a little lighter, keeping its hue and saturation (the icon's highlight). */
private fun lighter(c: Color, dl: Float): Color {
    val mx = maxOf(c.red, c.green, c.blue); val mn = minOf(c.red, c.green, c.blue)
    val l = (mx + mn) / 2f; val d = mx - mn
    if (d == 0f) return Color.hsl(0f, 0f, (l + dl).coerceIn(0f, 1f))
    val s = d / (1f - Math.abs(2f * l - 1f))
    val h = when (mx) { c.red -> ((c.green - c.blue) / d + (if (c.green < c.blue) 6f else 0f)); c.green -> (c.blue - c.red) / d + 2f; else -> (c.red - c.green) / d + 4f } * 60f
    return Color.hsl(h, s.coerceIn(0f, 1f), (l + dl).coerceIn(0f, 1f))
}

/** The Armchair mark: a glowing A with a play button in it, with no tile behind it: drawn like the app icon and banner, in the theme's own accent ([body]). [ink] is no longer used. */
@Composable
fun ArmchairLogo(size: androidx.compose.ui.unit.Dp, body: Color = Th.accent, @Suppress("UNUSED_PARAMETER") ink: Color = Th.bg, dx: Float = 0f, dy: Float = 0f) {
    val col = body
    Canvas(Modifier.size(size)) {
        val k = this.size.minDimension / 100f
        val hi = lighter(col, 0.17f)
        val m = 0.88f
        fun pt(x: Float, y: Float) = Offset((6f + dx + x * m) * k, (3f + dy + y * m) * k)
        val a = Path().apply { moveTo(pt(22f, 85f).x, pt(22f, 85f).y); lineTo(pt(50f, 19f).x, pt(50f, 19f).y); lineTo(pt(78f, 85f).x, pt(78f, 85f).y) }
        val round = { w: Float -> Stroke(w * m * k, cap = androidx.compose.ui.graphics.StrokeCap.Round, join = androidx.compose.ui.graphics.StrokeJoin.Round) }
        val t = Path().apply { moveTo(pt(43.5f, 59f).x, pt(43.5f, 59f).y); lineTo(pt(43.5f, 77f).x, pt(43.5f, 77f).y); lineTo(pt(59f, 68f).x, pt(59f, 68f).y); close() }
        if (android.os.Build.VERSION.SDK_INT >= 28) {      // the banner's glow: the A and the triangle, blurred behind them
            val blur = 6f * m * k
            drawContext.canvas.let { cv ->
                val glow = androidx.compose.ui.graphics.Paint().apply {
                    isAntiAlias = true; color = hi.copy(alpha = 0.55f)
                    style = androidx.compose.ui.graphics.PaintingStyle.Stroke; strokeWidth = 13f * m * k
                    strokeCap = androidx.compose.ui.graphics.StrokeCap.Round; strokeJoin = androidx.compose.ui.graphics.StrokeJoin.Round
                    asFrameworkPaint().maskFilter = android.graphics.BlurMaskFilter(blur, android.graphics.BlurMaskFilter.Blur.NORMAL)
                }
                cv.drawPath(a, glow)
                glow.style = androidx.compose.ui.graphics.PaintingStyle.Fill; cv.drawPath(t, glow)
                glow.style = androidx.compose.ui.graphics.PaintingStyle.Stroke; glow.strokeWidth = 3.5f * m * k; cv.drawPath(t, glow)
            }
        }
        drawPath(a, androidx.compose.ui.graphics.Brush.linearGradient(listOf(hi, col), start = pt(35f, 19f), end = pt(65f, 85f)), style = round(13f))
        drawPath(t, hi); drawPath(t, hi, style = round(3.5f))
    }
}

/** Covers everything until the first channel list has arrived (or failed), then fades out. */
@Composable
fun Splash(booted: Boolean, status: String) = WithFs {
    val fs = LocalFs.current
    val a by animateFloatAsState(if (booted) 0f else 1f, tween(if (m0()) 450 else 0), label = "splash")
    if (a <= 0f) return@WithFs
    Box(Modifier.fillMaxSize().alpha(a).background(Th.bg), contentAlignment = Alignment.Center) {
        Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(fs * 1.4f)) {
            ArmchairLogo(fs * 8f, dx = -1f, dy = 23f)   // nudged left and down so the A sits centred over the text
            Row {
                Text("Armchair", color = Th.text, fontSize = fsp(3f), fontWeight = FontWeight.Bold)
                Text("IPTV", color = Th.accent, fontSize = fsp(3f))
            }
            // A plain picture that the render thread turns by itself: one long, steady turn (about 15 minutes' worth), started once. It needs nothing from the
            // main thread, which is busy loading the channels, so it keeps moving smoothly.
            val accent = Th.accent.toArgb()
            androidx.compose.ui.viewinterop.AndroidView(
                factory = { c ->
                    android.widget.ImageView(c).apply {
                        setImageResource(R.drawable.splash_spinner_vd)
                        setLayerType(android.view.View.LAYER_TYPE_HARDWARE, null)
                        post { animate().rotationBy(360f * 1000).setDuration(900L * 1000).setInterpolator(android.view.animation.LinearInterpolator()).start() }
                    }
                },
                update = { it.setColorFilter(accent, android.graphics.PorterDuff.Mode.SRC_IN) },
                onRelease = { it.animate().cancel() },
                modifier = Modifier.size(fs * 3f))
            Text(status, color = Th.muted, fontSize = fsp(1f))
        }
    }
}

private fun m0() = Th.motionOn
