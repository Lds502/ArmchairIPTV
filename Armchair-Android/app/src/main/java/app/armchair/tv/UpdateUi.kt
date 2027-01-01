package app.armchair.tv

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.*
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

/** A newer version: says what it is and asks. Update now downloads it, checks it and opens Android's installer. Up / Down choose, OK picks, Back closes. */
@Composable
fun UpdateDialog(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val rows = m.updRows()
    val fr = remember { FocusRequester() }
    LaunchedEffect(m.updPhase) { fr.requestFocus() }
    fun leave() { rows.firstOrNull { it.first == "later" || it.first == "cancel" }?.let { m.updAct(it.first) } }
    fun choose(i: Int) { rows.getOrNull(i)?.let { m.updAct(it.first) } }
    Box(Modifier.fillMaxSize().background(Th.bg.copy(alpha = 0.78f)).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
        if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent e.key in listOf(Key.DirectionCenter, Key.Enter, Key.NumPadEnter)
        when (e.key) {
            Key.DirectionUp -> { if (m.updIdx > 0) m.updIdx--; true }
            Key.DirectionDown -> { if (m.updIdx < rows.size - 1) m.updIdx++; true }
            Key.DirectionCenter, Key.Enter, Key.NumPadEnter -> { if (e.nativeKeyEvent.repeatCount == 0) choose(m.updIdx); true }
            Key.Back, Key.Escape -> { leave(); true }
            else -> true
        }
    }.clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { leave() }, contentAlignment = Alignment.Center) {
        Column(Modifier.width(fs * 26f).clip(RoundedCornerShape(fs * Th.cr * 0.7f)).background(Th.popup).clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) {}.padding(fs * 1.2f),
            verticalArrangement = Arrangement.spacedBy(fs * 0.4f)) {
            Text(m.updTitle(), color = Th.text, fontSize = fsp(1.2f), fontWeight = FontWeight.Bold, maxLines = 3, overflow = TextOverflow.Ellipsis)
            if (m.updText.isNotEmpty()) Text(m.updText, color = Th.muted, fontSize = fsp(1f), maxLines = 12, overflow = TextOverflow.Ellipsis)
            if (m.updFrac >= 0f) {
                Spacer(Modifier.height(fs * 0.2f))
                Box(Modifier.fillMaxWidth().height(fs * 0.5f).clip(RoundedCornerShape(fs * 0.25f)).background(Th.surface)) {
                    Box(Modifier.fillMaxWidth(m.updFrac.coerceIn(0f, 1f)).fillMaxHeight().background(Th.accent))
                }
            }
            Spacer(Modifier.height(fs * 0.3f))
            rows.forEachIndexed { i, r ->
                val here = i == m.updIdx
                Box(Modifier.fillMaxWidth().height(fs * 2.5f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.surface)
                    .clickable { choose(i) }.padding(horizontal = fs * 1f), contentAlignment = Alignment.CenterStart) {
                    Text(r.second, color = if (here) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = if (here) FontWeight.Bold else FontWeight.Normal, maxLines = 1)
                }
            }
        }
    }
}
