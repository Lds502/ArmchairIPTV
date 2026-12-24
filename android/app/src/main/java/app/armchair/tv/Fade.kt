package app.armchair.tv

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.tween
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.graphicsLayer

/** Fades its content in when it first appears ([quick]: coming up out of black, so only one frame is waited out). Does nothing with Animations off, or when [enabled] is false. */
@Composable
fun FadeIn(enabled: Boolean = true, ms: Int = 280, quick: Boolean = false, onDone: (() -> Unit)? = null, content: @Composable () -> Unit) {
    val on = enabled && Th.motionOn
    val full = Th.motionFull
    val a = remember { Animatable(if (on) 0f else 1f) }
    // wait out the screen's first (heavy) frames, so the fade is not used up before the first one that can be seen
    LaunchedEffect(Unit) { if (on) { androidx.compose.runtime.withFrameNanos { }; if (!quick) androidx.compose.runtime.withFrameNanos { }; a.animateTo(1f, tween(if (full) ms else 150, easing = androidx.compose.animation.core.FastOutSlowInEasing)) }; onDone?.invoke() }
    Box(Modifier.fillMaxSize().graphicsLayer { alpha = a.value; val k = if (full) 0.94f + 0.06f * a.value else 1f; scaleX = k; scaleY = k }) { content() }
}

/** How long the picture takes to grow out of the guide's preview tile and shrink back into it. */
fun growMs(): Int = if (Th.motionFull) 340 else 220
