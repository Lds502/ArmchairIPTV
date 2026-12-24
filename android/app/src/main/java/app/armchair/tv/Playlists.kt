package app.armchair.tv

import android.content.Context
import android.util.JsonReader
import android.util.JsonToken
import android.util.JsonWriter
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.border
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.layout.positionInParent
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.*
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.io.File
import java.util.UUID

/** The channel list kept on disk, so the app opens at once and the network renews it afterwards. */
object PlaylistCache {
    private fun file(ctx: Context, id: String) = File(ctx.filesDir, "playlist-$id.json")

    fun write(ctx: Context, id: String, pl: Playlist) {
        val tmp = File(file(ctx, id).path + ".part")
        JsonWriter(tmp.bufferedWriter()).use { w ->
            w.beginObject()
            w.name("t").value(System.currentTimeMillis())
            w.name("epg").value(pl.epgUrl ?: "")
            w.name("c").beginArray()
            for (c in pl.channels) {
                w.beginArray()
                w.value(c.id).value(c.name).value(c.group).value(c.logo ?: "").value(c.url).value(c.epgId ?: "")
                    .value(c.streamId ?: "").value(c.archiveDays.toLong()).value(c.num.toLong())
                w.endArray()
            }
            w.endArray(); w.endObject()
        }
        val f = file(ctx, id)
        if (!tmp.renameTo(f)) { f.delete(); tmp.renameTo(f) }
    }

    /** The playlist and when it was saved, or null. */
    fun read(ctx: Context, id: String): Pair<Playlist, Long>? {
        val f = file(ctx, id)
        if (!f.exists()) return null
        return try {
            JsonReader(f.bufferedReader()).use { r ->
                var t = 0L; var epg: String? = null
                val out = ArrayList<Channel>()
                val ids = UrlIds()
                r.beginObject()
                while (r.hasNext()) when (r.nextName()) {
                    "t" -> t = r.nextLong()
                    "epg" -> epg = r.nextString().ifBlank { null }
                    "c" -> {
                        r.beginArray()
                        while (r.hasNext()) {
                            r.beginArray()
                            val id0 = r.nextString(); val name = r.nextString(); val group = r.nextString()
                            val logo = r.nextString(); val url = r.nextString(); val epgId = r.nextString()
                            val sid = r.nextString(); val arch = r.nextInt(); val num = r.nextInt()
                            r.endArray()
                            out += Channel(id = if (sid.isBlank()) ids.next(url) else id0, name = name, group = group, logo = logo.ifBlank { null }, url = url,
                                epgId = epgId.ifBlank { null }, streamId = sid.ifBlank { null }, archiveDays = arch, num = num)
                        }
                        r.endArray()
                    }
                    else -> r.skipValue()
                }
                r.endObject()
                if (out.isEmpty()) null else Playlist(out, epg) to t
            }
        } catch (_: Exception) { f.delete(); null }
    }

    fun delete(ctx: Context, id: String) { file(ctx, id).delete() }
}

private val KINDS = listOf("xtream" to "Xtream Codes (server + login)", "m3u" to "M3U playlist (URL)",
    "stalker" to "Stalker / Ministra portal (URL + MAC)")
private val LOGIN_KINDS = listOf("xtream")
fun kindName(k: String) = mapOf("xtream" to "Xtream Codes", "m3u" to "M3U playlist", "stalker" to "Stalker", "enigma2" to "Enigma2", "tvheadend" to "Tvheadend", "hdhomerun" to "HDHomeRun")[k] ?: k
private val REFRESH = listOf("never" to "Never", "start" to "At every start", "6h" to "Every 6 hours", "12h" to "Every 12 hours", "24h" to "Every day")

/**
 * Add or edit a playlist, one question at a time. Each step puts its box near the top of the screen,
 * so the on-screen keyboard (which fills the lower half) never covers what is being typed.
 */
@Composable
fun SetupScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val edit = m.setupEdit
    var name by remember { mutableStateOf(edit?.name ?: "") }
    var kindIdx by remember { mutableIntStateOf(KINDS.indexOfFirst { it.first == edit?.kind }.coerceAtLeast(0)) }
    var server by remember { mutableStateOf(edit?.server ?: "") }
    var user by remember { mutableStateOf(edit?.user ?: "") }
    var pass by remember { mutableStateOf(edit?.pass ?: "") }
    var epg by remember { mutableStateOf(edit?.epg ?: "") }
    var refIdx by remember { mutableIntStateOf(REFRESH.indexOfFirst { it.first == edit?.refresh }.coerceAtLeast(0)) }
    val kind = KINDS[kindIdx].first
    val steps = buildList {
        add("kind"); add("server")
        if (kind in LOGIN_KINDS) { add("user"); add("pass") } else if (kind == "stalker") add("user")
        add("name"); add("guide"); add("refresh")
    }
    var si by remember { mutableIntStateOf(if (edit != null) 1 else 0) }    // editing starts at the address; Back reaches the type
    if (si >= steps.size) si = steps.size - 1
    val step = steps[si]
    val typing = step != "kind" && step != "refresh"
    val forced = m.playlists.isEmpty()
    val fr = remember { FocusRequester() }
    val root = remember { FocusRequester() }
    var onBtn by remember(step) { mutableStateOf(false) }      // the Next / Skip button holds the selection (Down from the box)
    val keyboard = androidx.compose.ui.platform.LocalSoftwareKeyboardController.current
    LaunchedEffect(step) {
        if (typing) fr.requestFocus() else { root.requestFocus(); keyboard?.hide() }
    }

    fun submit() {
        m.signIn(Saved(edit?.id ?: UUID.randomUUID().toString(), name, kind, server, if (kind in LOGIN_KINDS || kind == "stalker") user else "", if (kind in LOGIN_KINDS) pass else "", epg, REFRESH[refIdx].first), edit != null)
    }
    fun next() {
        if (m.setupBusy) return
        m.setupMsg = ""
        // Every step can be passed over; the address is asked for at the end, where it is needed
        if (step == "refresh") { if (server.isBlank()) { si = steps.indexOf("server"); m.setupMsg = "Enter the address first." } else submit() } else si++
    }
    fun back(): Boolean {
        if (m.setupBusy) return true
        m.setupMsg = ""
        if (si > 0) { si--; return true }
        if (!forced) { m.closeSetup(); return true }
        return false
    }

    val title = when (step) {
        "kind" -> if (edit != null) "Edit playlist" else if (forced) "Add your playlist" else "Add a playlist"
        "server" -> if (kind == "m3u") "Playlist address" else if (kind == "stalker") "Portal address" else "Server address or link"
        "user" -> if (kind == "stalker") "MAC address" else "Username"
        "pass" -> "Password"
        "name" -> "Name (optional)"
        "guide" -> "Custom TV guide links (optional)"
        else -> "Auto-refresh"
    }
    val help = when (step) {
        "kind" -> "What kind of playlist is it? Most providers give you Xtream Codes or an M3U link."
        "server" -> when (kind) {
            "m3u" -> "The address of an .m3u playlist."
            "stalker" -> "The portal address, often ending in /c/."
            else -> "Your provider's server with its port, or paste the whole link your provider gave you."
        }
        "user" -> if (kind == "stalker") "The MAC address your provider registered." else "Not needed when the link already has it. You can skip it."
        "pass" -> "Not needed when the link already has it."
        "name" -> "How this playlist is shown in the app. You can skip it to use the provider's address."
        "guide" -> "Only if you have your own XMLTV guide links. For more than one, put a space between them. You can skip it to use the provider's."
        else -> "How often the channel list is fetched again. Left and Right change it."
    }
    val hint = when (step) {
        "server" -> if (kind == "m3u") "https://example.com/playlist.m3u" else "http://example.com:8080"
        "user" -> if (kind == "stalker") "00:1A:79:00:00:00" else ""
        "name" -> "e.g. My provider"
        else -> ""
    }

    if (Th.touch) androidx.activity.compose.BackHandler(enabled = !(forced && si == 0)) { back() }
    Box(
        Modifier.fillMaxSize().background(Th.bg).focusRequester(root).focusable().onPreviewKeyEvent { e ->
            if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent false
            val enter = e.key == Key.Enter || e.key == Key.NumPadEnter || e.key == Key.DirectionCenter
            when {
                // On a typing step the remote's OK opens the keyboard (again, if it was closed); going on is Down, or the Next / Skip button. A keyboard's Enter goes on.
                typing && onBtn && enter -> { if (e.nativeKeyEvent.repeatCount == 0) next(); true }
                typing && onBtn && e.key == Key.DirectionUp -> { onBtn = false; try { fr.requestFocus() } catch (_: Throwable) {}; true }
                typing && !onBtn && (e.key == Key.DirectionDown || e.key == Key.Tab) -> { onBtn = true; keyboard?.hide(); try { root.requestFocus() } catch (_: Throwable) {}; true }
                typing && onBtn && (e.key == Key.DirectionDown || e.key == Key.Tab) -> true
                typing && e.key == Key.DirectionCenter -> { if (e.nativeKeyEvent.repeatCount == 0) { try { fr.requestFocus() } catch (_: Throwable) {}; keyboard?.show() }; true }
                enter -> { if (e.nativeKeyEvent.repeatCount == 0) next(); true }
                e.key == Key.DirectionUp -> { if (step == "kind") kindIdx = (kindIdx - 1).coerceAtLeast(0); true }
                e.key == Key.DirectionDown || e.key == Key.Tab -> { if (step == "kind") kindIdx = (kindIdx + 1).coerceAtMost(KINDS.size - 1); true }
                e.key == Key.DirectionLeft && step == "refresh" -> { refIdx = (refIdx + REFRESH.size - 1) % REFRESH.size; true }
                e.key == Key.DirectionRight && step == "refresh" -> { refIdx = (refIdx + 1) % REFRESH.size; true }
                (e.key == Key.DirectionLeft || e.key == Key.DirectionRight) && !typing -> true
                e.key == Key.Back || e.key == Key.Escape -> back()
                else -> false
            }
        }
    ) {
        // touch: a Back row at the top (the first step of a first-time set-up has nowhere to go back to)
        if (Th.touch && (si > 0 || !forced)) Row(Modifier.align(Alignment.TopStart).height(fs * 3.2f).clickable { back() }.padding(horizontal = fs), verticalAlignment = Alignment.CenterVertically) {
            Text("\u2039", color = Th.accent, fontSize = fsp(2.2f), fontWeight = FontWeight.Bold)
            Spacer(Modifier.width(fs * 0.6f))
            Text("Back", color = Th.text, fontSize = fsp(1.05f))
        }
        Column(Modifier.align(Alignment.TopCenter).padding(top = if (Th.touch) fs * 3.6f else fs * 2.2f).width(minOf(fs * 40f, maxWidthOf(0.88f))), verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
            Text(if (step == "kind") "" else KINDS[kindIdx].second.substringBefore(" ("), color = Th.faint, fontSize = fsp(0.8f), maxLines = 1)
            Text(title, color = Th.text, fontSize = fsp(1.9f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(help, color = Th.muted, fontSize = fsp(0.9f))
            Spacer(Modifier.height(fs * 0.4f))
            when (step) {
                "kind" -> KINDS.forEachIndexed { i, k ->
                    val here = i == kindIdx
                    Box(Modifier.fillMaxWidth().height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.3f)).background(if (here) Th.accent else Th.field)
                        .border(if (here) 3.dp else 1.dp, if (here) Th.accent else Th.line, RoundedCornerShape(fs * Th.cr * 0.3f))
                        .then(if (Th.touch) Modifier.clickable { kindIdx = i; next() } else Modifier).padding(horizontal = fs * 0.8f),      // a tap picks the type and goes on
                        contentAlignment = Alignment.CenterStart) {
                        Text(k.second, color = if (here) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = if (here) FontWeight.Bold else FontWeight.Normal, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
                "refresh" -> {
                    Box(Modifier.fillMaxWidth().height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.3f)).background(Th.field)
                        .border(3.dp, Th.accent, RoundedCornerShape(fs * Th.cr * 0.3f))) {
                        Text("‹", color = Th.accent, fontSize = fsp(1.4f), modifier = Modifier.align(Alignment.CenterStart)
                            .then(if (Th.touch) Modifier.clickable { refIdx = (refIdx + REFRESH.size - 1) % REFRESH.size } else Modifier).padding(horizontal = fs * 0.9f, vertical = fs * 0.3f))
                        Text(REFRESH[refIdx].second, color = Th.text, fontSize = fsp(1.1f), modifier = Modifier.align(Alignment.Center))
                        Text("›", color = Th.accent, fontSize = fsp(1.4f), modifier = Modifier.align(Alignment.CenterEnd)
                            .then(if (Th.touch) Modifier.clickable { refIdx = (refIdx + 1) % REFRESH.size } else Modifier).padding(horizontal = fs * 0.9f, vertical = fs * 0.3f))
                    }
                    Spacer(Modifier.height(fs * 0.4f))
                    Box(Modifier.fillMaxWidth().height(fs * 3f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(Th.accent)
                        .then(if (Th.touch) Modifier.clickable { next() } else Modifier), contentAlignment = Alignment.Center) {
                        Text(if (m.setupBusy) "Checking..." else if (edit != null) "Check and save" else "Sign in and save", color = Th.bg, fontSize = fsp(1.15f), fontWeight = FontWeight.Bold)
                    }
                }
                else -> key(step) {
                    val value = when (step) { "server" -> server; "user" -> user; "pass" -> pass; "name" -> name; else -> epg }
                    val set: (String) -> Unit = { v -> when (step) { "server" -> server = v; "user" -> user = v; "pass" -> pass = v; "name" -> name = v; else -> epg = v } }
                    StepField(value, set, hint, step == "pass", fr, if (step == "pass" || step == "guide") ImeAction.Done else ImeAction.Next) {
                        // the keyboard's own Next / Done only closes it: what was typed stays on screen, and the app's Next button goes on
                        onBtn = true; keyboard?.hide(); try { root.requestFocus() } catch (_: Throwable) {}
                    }
                    // Optional answers are skipped with one press; the others go on once something is there
                    val optional = (step == "user" && kind != "stalker") || step == "pass" || step == "name" || step == "guide"
                    val label = if (optional && value.isBlank()) "Skip" else "Next"
                    Spacer(Modifier.height(fs * 0.3f))
                    Box(Modifier.fillMaxWidth().height(fs * 2.6f).clip(RoundedCornerShape(fs * Th.cr * 0.3f)).background(if (onBtn) Th.accent else Th.surface)
                        .border(if (onBtn) 3.dp else 1.dp, if (onBtn) Th.accent else Th.line, RoundedCornerShape(fs * Th.cr * 0.3f)).clickable { next() }, contentAlignment = Alignment.Center) {
                        Text("$label  ›", color = if (onBtn) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold)
                    }
                }
            }
            if (m.setupMsg.isNotEmpty()) Text(m.setupMsg, color = if (m.setupBusy) Th.muted else Th.warn, fontSize = fsp(1f))
        }
    }
}

@Composable
private fun maxWidthOf(f: Float): androidx.compose.ui.unit.Dp {
    val w = androidx.compose.ui.platform.LocalConfiguration.current.screenWidthDp.dp
    return w * f
}

/** The one text box of a step: large, and the keyboard's own Next / Done key goes on to the next step. */
@Composable
private fun StepField(value: String, onChange: (String) -> Unit, hint: String, secret: Boolean, fr: FocusRequester, ime: ImeAction, go: () -> Unit) {
    val fs = LocalFs.current
    Box(Modifier.fillMaxWidth().height(fs * 3.2f).clip(RoundedCornerShape(fs * Th.cr * 0.3f)).background(Th.field)
        .border(3.dp, Th.accent, RoundedCornerShape(fs * Th.cr * 0.3f)).padding(horizontal = fs * 0.8f), contentAlignment = Alignment.CenterStart) {
        BasicTextField(value, onChange, singleLine = true, modifier = Modifier.fillMaxWidth().focusRequester(fr),
            textStyle = TextStyle(color = Th.text, fontSize = fsp(1.3f)), cursorBrush = SolidColor(Th.accent),
            visualTransformation = if (secret) PasswordVisualTransformation() else VisualTransformation.None,
            keyboardOptions = androidx.compose.foundation.text.KeyboardOptions(imeAction = ime,
                keyboardType = if (secret) androidx.compose.ui.text.input.KeyboardType.Password else androidx.compose.ui.text.input.KeyboardType.Text),
            keyboardActions = androidx.compose.foundation.text.KeyboardActions(onNext = { go() }, onDone = { go() }))
        if (value.isEmpty() && hint.isNotEmpty()) Text(hint, color = Th.faint, fontSize = fsp(1.2f), maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** The saved playlists: use one, edit it, remove it, or add another. */
@Composable
fun PlaylistsScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val rows = m.playlists
    var cur by remember { mutableIntStateOf(rows.indexOfFirst { it.id == m.activeId }.coerceAtLeast(0)) }
    var act by remember { mutableIntStateOf(0) }
    var asking by remember { mutableStateOf(false) }
    var keep by remember { mutableStateOf(true) }
    if (cur > rows.size) cur = rows.size
    val fr = remember { FocusRequester() }
    LaunchedEffect(Unit) { fr.requestFocus() }
    if (Th.touch) androidx.activity.compose.BackHandler { if (asking) asking = false else m.playlistsOpen = false }
    fun activate() {
        if (cur >= rows.size) m.openSetup(null)
        else when (act) { 0 -> m.usePlaylist(rows[cur].id); 1 -> m.openSetup(rows[cur]); else -> { keep = true; asking = true } }
    }
    Box(
        Modifier.fillMaxSize().background(Th.bg).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
            if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent e.key == Key.DirectionCenter || e.key == Key.Enter
            val ok = e.key == Key.DirectionCenter || e.key == Key.Enter || e.key == Key.NumPadEnter
            if (asking) {
                when {
                    e.key == Key.DirectionLeft || e.key == Key.DirectionRight -> keep = !keep
                    ok -> { if (keep) asking = false else { asking = false; act = 0; m.removePlaylist(rows[cur].id) } }
                    e.key == Key.Back || e.key == Key.Escape -> asking = false
                }
                return@onPreviewKeyEvent true
            }
            when {
                e.key == Key.DirectionUp -> { cur = (cur - 1).coerceAtLeast(0); act = 0; true }
                e.key == Key.DirectionDown -> { cur = (cur + 1).coerceAtMost(rows.size); act = 0; true }
                e.key == Key.DirectionLeft && cur < rows.size -> { act = (act - 1).coerceAtLeast(0); true }
                e.key == Key.DirectionRight && cur < rows.size -> { act = (act + 1).coerceAtMost(2); true }
                ok -> { if (e.nativeKeyEvent.repeatCount == 0) activate(); true }
                e.key == Key.Back || e.key == Key.Escape -> { m.playlistsOpen = false; true }
                else -> false
            }
        }
    ) {
        Column(Modifier.align(Alignment.Center).width(minOf(fs * 40f, maxWidthOf(0.88f))), verticalArrangement = Arrangement.spacedBy(fs * 0.4f)) {
            Text("Playlists", color = Th.text, fontSize = fsp(1.9f), fontWeight = FontWeight.Bold)
            Text("Up / Down choose, Left / Right pick Use, Edit or Remove, Enter does it.", color = Th.muted, fontSize = fsp(0.85f))
            Spacer(Modifier.height(fs * 0.3f))
            for (i in 0..rows.size) {
                val here = i == cur
                Box(Modifier.fillMaxWidth().height(fs * 4.2f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (here) Th.accent else Th.surface)
                    .then(if (Th.touch) Modifier.clickable { if (i >= rows.size) m.openSetup(null) else { cur = i; act = 0 } } else Modifier)) {      // a tap chooses the row (the last one adds)
                    if (i < rows.size) {
                        val p = rows[i]
                        Column(Modifier.align(Alignment.CenterStart).padding(start = fs * 1.2f)) {
                            Text(p.name, color = if (here) Th.bg else Th.text, fontSize = fsp(1.25f), fontWeight = FontWeight.Bold, maxLines = 1)
                            Text(kindName(p.kind) + "   •   " + hostOf(p.server) + if (p.id == m.activeId) "   •   in use" else "",
                                color = if (here) Th.bg else Th.muted, fontSize = fsp(0.85f), maxLines = 1)
                        }
                        if (here) Row(Modifier.align(Alignment.CenterEnd).padding(end = fs), horizontalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
                            listOf("Use", "Edit", "Remove").forEachIndexed { k, label ->
                                val on = act == k
                                Box(Modifier.width(fs * (if (k == 2) 5.8f else 4.4f)).height(fs * 2.2f).clip(RoundedCornerShape(fs * Th.cr * 1.1f))
                                    .background(if (on) Th.bg else Color.Transparent).border(2.dp, Th.bg, RoundedCornerShape(fs * Th.cr * 1.1f))
                                    .then(if (Th.touch) Modifier.clickable { cur = i; act = k; activate() } else Modifier), contentAlignment = Alignment.Center) {
                                    Text(label, color = if (on) (if (k == 2) Th.warn else Th.accent) else Th.bg, fontSize = fsp(1f), fontWeight = FontWeight.Bold)
                                }
                            }
                        }
                    } else Text("+  Add a playlist", color = if (here) Th.bg else Th.text, fontSize = fsp(1.25f), fontWeight = FontWeight.Bold,
                        modifier = Modifier.align(Alignment.CenterStart).padding(start = fs * 1.2f))
                }
            }
        }
        if (asking) Box(Modifier.fillMaxSize().background(Color(0xCC000000)), contentAlignment = Alignment.Center) {
            Column(Modifier.width(fs * 30f).clip(RoundedCornerShape(fs * Th.cr * 0.8f)).background(Th.surface).border(1.dp, Th.line, RoundedCornerShape(fs * Th.cr * 0.8f)).padding(fs * 1.5f),
                horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(fs * 0.8f)) {
                Text("Remove “${rows.getOrNull(cur)?.name.orEmpty()}”?", color = Th.text, fontSize = fsp(1.5f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                Text("The playlist is deleted from this app. You can add it again later.", color = Th.muted, fontSize = fsp(0.9f), textAlign = TextAlign.Center)
                Row(horizontalArrangement = Arrangement.spacedBy(fs)) {
                    Box(Modifier.width(fs * 8f).height(fs * 2.8f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (keep) Th.accent else Th.field)
                        .then(if (Th.touch) Modifier.clickable { asking = false } else Modifier), contentAlignment = Alignment.Center) {
                        Text("Keep it", color = if (keep) Th.bg else Th.text, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold)
                    }
                    Box(Modifier.width(fs * 8f).height(fs * 2.8f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(if (keep) Th.field else Th.warn)
                        .then(if (Th.touch) Modifier.clickable { asking = false; act = 0; m.removePlaylist(rows[cur].id) } else Modifier), contentAlignment = Alignment.Center) {
                        Text("Remove", color = if (keep) Th.text else Th.bg, fontSize = fsp(1.1f), fontWeight = FontWeight.Bold)
                    }
                }
            }
        }
    }
}

/** Shown while a saved playlist loads, or when it could not be loaded. */
@Composable
fun ConnectScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    var cur by remember { mutableIntStateOf(0) }
    val fr = remember { FocusRequester() }
    LaunchedEffect(Unit) { fr.requestFocus() }
    Box(
        Modifier.fillMaxSize().background(Th.bg).focusRequester(fr).focusable().onPreviewKeyEvent { e ->
            if (e.type != KeyEventType.KeyDown || m.loading) return@onPreviewKeyEvent false
            when (e.key) {
                Key.DirectionUp -> { cur = 0; true }
                Key.DirectionDown -> { cur = 1; true }
                Key.DirectionCenter, Key.Enter, Key.NumPadEnter -> { if (e.nativeKeyEvent.repeatCount == 0) { if (cur == 0) m.reloadPlaylist() else m.playlistsOpen = true }; true }
                else -> false
            }
        },
        contentAlignment = Alignment.Center
    ) {
        Column(Modifier.width(fs * 30f), verticalArrangement = Arrangement.spacedBy(fs * 0.6f)) {
            Text(m.active?.name ?: "Armchair TV", color = Th.text, fontSize = fsp(1.9f), fontWeight = FontWeight.Bold, maxLines = 1)
            if (m.loading) Text("Loading channels…", color = Th.muted, fontSize = fsp(1.2f))
            else {
                Text(m.error ?: "Couldn't load the playlist.", color = Th.warn, fontSize = fsp(1.1f))
                Spacer(Modifier.height(fs * 0.4f))
                listOf("Try again", "Playlists").forEachIndexed { i, label ->
                    Box(Modifier.fillMaxWidth().height(fs * 3f).clip(RoundedCornerShape(fs * Th.cr * 0.4f)).background(if (cur == i) Th.accent else Th.surface)
                        .then(if (Th.touch) Modifier.clickable { if (i == 0) m.reloadPlaylist() else m.playlistsOpen = true } else Modifier), contentAlignment = Alignment.Center) {
                        Text(label, color = if (cur == i) Th.bg else Th.text, fontSize = fsp(1.15f), fontWeight = FontWeight.Bold)
                    }
                }
            }
        }
    }
}
