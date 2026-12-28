package app.armchair.tv

import androidx.compose.foundation.background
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
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import coil.compose.AsyncImage

/** Labelled facts in [cols] columns: the label quieter, the value in the accent colour. Rows with no value are left out. */
@Composable
fun InfoGrid(rows: List<Pair<String, String>>, cols: Int, labelW: Float = 7.2f, size: Float = 0.9f) {
    val fs = LocalFs.current
    val have = rows.filter { it.second.isNotBlank() }
    Column(verticalArrangement = Arrangement.spacedBy(fs * 0.25f)) {
        for (line in have.chunked(cols)) {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(fs * 0.8f)) {
                for ((label, value) in line) {
                    Row(Modifier.weight(1f), verticalAlignment = Alignment.Top) {
                        Text(label, color = Th.muted, fontSize = fsp(size * 0.95f), maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.width(fs * labelW))
                        Text(value, color = Th.accent, fontSize = fsp(size), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                    }
                }
                if (line.size < cols) for (n in line.size until cols) Spacer(Modifier.weight(1f))
            }
        }
    }
}

/** A title with its rating right after it: same size, bold, in the accent colour. */
@Composable
fun TitleWithRating(title: String, rating: String, size: Float, modifier: Modifier = Modifier) {
    val r = rating.toDoubleOrNull()?.takeIf { it > 0 }?.let { "%.1f".format(java.util.Locale.US, it) }
    Text(buildAnnotatedString {
        append(title)
        if (r != null) { append("   "); pushStyle(SpanStyle(color = Th.accent)); append(sym("★ $r")); pop() }
    }, color = Th.text, fontSize = fsp(size), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = modifier)
}

/** The film's page: facts on the left (title, rating, details, plot, file), the poster on the right, then Play and Watch trailer. */
@Composable
fun MovieInfoScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val item = m.infoItem ?: return@WithFs
    var d by remember(item.id) { mutableStateOf(item) }
    LaunchedEffect(item.id) { d = try { m.detailFor(item) } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { item } }
    val trailer = m.trailerFor(item.name, d.year.ifEmpty { item.year }, d.trailer)
    val buttons = listOf("Play") + (if (trailer.isNotEmpty()) listOf("Watch trailer") else emptyList())
    var cur by remember(item.id) { mutableIntStateOf(0) }
    val fr = remember { FocusRequester() }
    LaunchedEffect(Unit) { fr.requestFocus() }
    LaunchedEffect(m.resumeAsk == null) { if (m.resumeAsk == null) try { fr.requestFocus() } catch (_: Exception) {} }
    BoxWithConstraints(
        Modifier.fillMaxSize().background(Th.bg).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
            if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent e.key == Key.DirectionCenter || e.key == Key.Enter
            when (e.key) {
                Key.DirectionUp -> { if (cur > 0) cur--; true }
                Key.DirectionLeft -> { m.infoItem = null; true }
                Key.DirectionDown -> { if (cur < buttons.size - 1) cur++; true }
                Key.DirectionCenter, Key.Enter, Key.NumPadEnter -> {
                    if (e.nativeKeyEvent.repeatCount == 0) { if (cur == 0) m.playMovie(item) else m.openTrailer(trailer) }
                    true
                }
                Key.Back, Key.Escape -> { m.infoItem = null; true }
                else -> false
            }
        }
    ) {
        val H = maxHeight
        val panelW = minOf(fs * 78f, maxWidth * 0.94f)
        val x0 = (maxWidth - panelW) / 2
        val topY = maxOf(fs, H * 0.06f)
        val posterH = minOf(H - topY - fs * 2f, panelW * 0.36f * 1.5f)
        val textW = panelW - posterH / 1.5f - fs * 2f
        Column(Modifier.offset(x0, topY).width(textW)) {
            TitleWithRating(m.vodName(item.name), d.rating.ifEmpty { m.rated(item) }, 1.9f)
            Spacer(Modifier.height(fs * 0.8f))
            val released = d.released.ifEmpty { d.year.ifEmpty { item.year } }
            InfoGrid(listOf(
                "Runtime" to d.duration, "Released" to released, "Original title" to d.original, "Genre" to d.genre, "Country" to d.country,
                "Age rating" to d.age, "Director" to d.director, "Cast" to d.cast, "Added" to d.added), cols = 1, labelW = 8f)
            val plot = d.plot.ifEmpty { item.plot }
            if (plot.isNotBlank()) {
                Spacer(Modifier.height(fs * 1f))
                Text(plot, color = Th.text2, fontSize = fsp(0.95f), maxLines = 6, overflow = TextOverflow.Ellipsis)
            }
            // what the provider says about the file: only when it says more than the container
            if (d.fileRows.size > 1) { Spacer(Modifier.height(fs * 0.8f)); InfoGrid(d.fileRows, cols = 2, labelW = 6.4f, size = 0.85f) }
            Spacer(Modifier.height(fs * 1f))
            Row(horizontalArrangement = Arrangement.spacedBy(fs * 0.7f)) {
                buttons.forEachIndexed { i, label ->
                    val here = i == cur
                    Box(Modifier.height(fs * 2.4f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.surface).padding(horizontal = fs * 1.4f), contentAlignment = Alignment.Center) {
                        Text(sym(if (i == 0) "▸ $label" else "▸ $label"), color = if (here) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold, maxLines = 1)
                    }
                }
            }
            if (m.trailerError.isNotBlank()) { Spacer(Modifier.height(fs * 0.5f)); Text(m.trailerError, color = Th.warn, fontSize = fsp(0.9f), maxLines = 3) }
        }
        Box(Modifier.offset(x0 + panelW - posterH / 1.5f, topY).width(posterH / 1.5f).height(posterH).clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(Th.field)) {
            val img = d.icon.ifBlank { item.icon }
            if (img.isNotBlank()) AsyncImage(img, null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
        }
    }
}

/** "Continue from 12:34" / "Play from the beginning", over whatever is behind. Back (or Cancel) closes it. */
@Composable
fun ResumeMenu(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val ask = m.resumeAsk ?: return@WithFs
    val labels = listOf("Continue from " + Recorder.clock(ask.pos), "Play from the beginning", "Cancel")
    val fr = remember { FocusRequester() }
    LaunchedEffect(ask) { fr.requestFocus() }
    fun choose(i: Int) { m.resumeAsk = null; if (i < 2) ask.play(i == 1) }
    Box(Modifier.fillMaxSize().background(Th.bg.copy(alpha = 0.78f)).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
        if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent e.key in listOf(Key.DirectionCenter, Key.Enter, Key.NumPadEnter)
        when (e.key) {
            Key.DirectionUp -> { if (m.resumeIdx > 0) m.resumeIdx--; true }
            Key.DirectionDown -> { if (m.resumeIdx < labels.size - 1) m.resumeIdx++; true }
            Key.DirectionCenter, Key.Enter, Key.NumPadEnter -> { if (e.nativeKeyEvent.repeatCount == 0) choose(m.resumeIdx); true }
            Key.Back, Key.Escape -> { m.resumeAsk = null; true }
            else -> true
        }
    }, contentAlignment = Alignment.Center) {
        Column(Modifier.width(fs * 22f).clip(RoundedCornerShape(fs * Th.cr * 0.7f)).background(Th.popup).padding(fs * 1.2f), verticalArrangement = Arrangement.spacedBy(fs * 0.4f)) {
            Text(ask.title, color = Th.text, fontSize = fsp(1.2f), fontWeight = FontWeight.Bold, maxLines = 2, overflow = TextOverflow.Ellipsis)
            Spacer(Modifier.height(fs * 0.3f))
            labels.forEachIndexed { i, l ->
                val here = i == m.resumeIdx
                Box(Modifier.fillMaxWidth().height(fs * 2.5f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.surface).padding(horizontal = fs * 1f), contentAlignment = Alignment.CenterStart) {
                    Text(l, color = if (here) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = if (here) FontWeight.Bold else FontWeight.Normal, maxLines = 1)
                }
            }
        }
    }
}
