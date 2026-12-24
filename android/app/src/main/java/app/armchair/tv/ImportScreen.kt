package app.armchair.tv

import androidx.activity.compose.BackHandler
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
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow

/**
 * The first time a playlist is opened: its channels, film and show groups, search index and guide are fetched and kept, with a bar showing how far
 * it has got (what TiviMate and IPTV Smarters do on first launch). Back, OK or Skip carries on without waiting; what is left is fetched as you browse.
 * Shown over both the TV and the touch layouts.
 */
@Composable
fun ImportScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val fr = remember { FocusRequester() }
    LaunchedEffect(Unit) { try { fr.requestFocus() } catch (_: Exception) { } }
    BackHandler { m.skipImport() }
    Box(Modifier.fillMaxSize().background(Th.bg)
        .focusRequester(fr).focusable()
        .onPreviewKeyEvent { e ->
            // nothing behind this screen takes a key while it is up; OK skips
            if (e.type == KeyEventType.KeyDown && (e.key == Key.DirectionCenter || e.key == Key.Enter || e.key == Key.NumPadEnter)) m.skipImport()
            true
        }
        .clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { },
        contentAlignment = Alignment.Center) {
        Column(Modifier.widthIn(max = fs * 34f).fillMaxWidth(0.82f), horizontalAlignment = Alignment.CenterHorizontally) {
            Text("Setting up your playlist", color = Th.text, fontSize = fsp(1.7f), fontWeight = FontWeight.Bold, textAlign = TextAlign.Center)
            Spacer(Modifier.height(fs * 0.9f))
            Text(m.importText, color = Th.muted, fontSize = fsp(1.05f), maxLines = 1, overflow = TextOverflow.Ellipsis, textAlign = TextAlign.Center)
            Spacer(Modifier.height(fs * 0.9f))
            Box(Modifier.fillMaxWidth().height(fs * 0.6f).clip(RoundedCornerShape(50)).background(Th.surface)) {
                Box(Modifier.fillMaxWidth(m.importFrac.coerceIn(0.03f, 1f)).fillMaxHeight().clip(RoundedCornerShape(50)).background(Th.accent))
            }
            Spacer(Modifier.height(fs * 1.2f))
            TButton("Skip", false) { m.skipImport() }
        }
    }
}
