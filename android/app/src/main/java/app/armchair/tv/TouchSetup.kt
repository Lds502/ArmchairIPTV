package app.armchair.tv

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.util.UUID

private val T_KINDS = listOf("xtream" to "Xtream Codes", "m3u" to "M3U link", "stalker" to "Stalker portal")
private val T_KIND_HELP = mapOf(
    "xtream" to "Most providers give you a server address, a username and a password. You can also paste the whole link.",
    "m3u" to "The address of an .m3u playlist.",
    "stalker" to "The portal address (often ending in /c/) and the MAC address your provider registered.")
private val T_REFRESH = listOf("never" to "Never", "start" to "Every start", "6h" to "6 hours", "12h" to "12 hours", "24h" to "Daily")

/** Phone and tablet version of "add / edit a playlist": the whole form on one scrolling page (the TV one asks one question at a time). */
@Composable
fun TouchSetupScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val edit = m.setupEdit
    val forced = m.playlists.isEmpty()
    var kind by remember { mutableStateOf(edit?.kind?.takeIf { k -> T_KINDS.any { it.first == k } } ?: "xtream") }
    var server by remember { mutableStateOf(edit?.server ?: "") }
    var user by remember { mutableStateOf(edit?.user ?: "") }
    var pass by remember { mutableStateOf(edit?.pass ?: "") }
    var name by remember { mutableStateOf(edit?.name ?: "") }
    var epg by remember { mutableStateOf(edit?.epg ?: "") }
    var refresh by remember { mutableStateOf(edit?.refresh ?: "start") }
    var showPass by remember { mutableStateOf(false) }
    var more by remember { mutableStateOf(edit != null && (edit.epg.isNotBlank() || edit.refresh != "start")) }
    val focus = LocalFocusManager.current
    val shape = RoundedCornerShape(fs * Th.cr * 0.5f)

    fun submit() {
        if (m.setupBusy) return
        if (server.isBlank()) { m.setupMsg = if (kind == "m3u") "Enter the playlist address first." else "Enter the server address first."; return }
        m.setupMsg = ""
        focus.clearFocus()
        m.signIn(Saved(edit?.id ?: UUID.randomUUID().toString(), name, kind, server, if (kind == "xtream" || kind == "stalker") user else "", if (kind == "xtream") pass else "", epg, refresh), edit != null)
    }
    BackHandler(enabled = !forced) { if (!m.setupBusy) m.closeSetup() }

    Column(Modifier.fillMaxSize().background(Th.bg)) {
        if (!forced) BackRow(if (edit != null) "Edit playlist" else "Add a playlist") { m.closeSetup() }
        Column(Modifier.weight(1f).verticalScroll(rememberScrollState()).padding(horizontal = fs * 1.2f, vertical = fs * 0.6f).widthIn(max = fs * 44f).align(Alignment.CenterHorizontally),
            verticalArrangement = Arrangement.spacedBy(fs * 0.9f)) {
            if (forced) {
                Spacer(Modifier.height(fs * 1.4f))
                Text("Add your playlist", color = Th.text, fontSize = fsp(2.1f), fontWeight = FontWeight.Bold)
                Text("Sign in to your provider. It is checked, then set up once so everything opens quickly after.", color = Th.muted, fontSize = fsp(0.95f))
            }
            // type: three chips
            Row(horizontalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
                T_KINDS.forEach { (k, label) ->
                    val on = kind == k
                    Box(Modifier.weight(1f).height(fs * 3.2f).clip(shape).background(if (on) Th.accent else Th.field)
                        .border(1.dp, if (on) Th.accent else Th.line, shape).clickable { kind = k; m.setupMsg = "" }, contentAlignment = Alignment.Center) {
                        Text(label, color = if (on) Th.bg else Th.text, fontSize = fsp(0.95f), fontWeight = if (on) FontWeight.Bold else FontWeight.Normal, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
            Text(T_KIND_HELP[kind] ?: "", color = Th.muted, fontSize = fsp(0.85f))

            TField(if (kind == "m3u") "Playlist address" else if (kind == "stalker") "Portal address" else "Server address or link",
                server, { server = it }, if (kind == "m3u") "https://example.com/playlist.m3u" else "http://example.com:8080", KeyboardType.Uri, ImeAction.Next) { focus.moveFocus(FocusDirection.Down) }
            if (kind == "xtream") {
                TField("Username", user, { user = it }, "", KeyboardType.Text, ImeAction.Next) { focus.moveFocus(FocusDirection.Down) }
                TField("Password", pass, { pass = it }, "", KeyboardType.Password, ImeAction.Next, secret = !showPass,
                    trailing = if (showPass) "Hide" else "Show", onTrailing = { showPass = !showPass }) { focus.moveFocus(FocusDirection.Down) }
            } else if (kind == "stalker") {
                TField("MAC address", user, { user = it }, "00:1A:79:00:00:00", KeyboardType.Ascii, ImeAction.Next) { focus.moveFocus(FocusDirection.Down) }
            }
            TField("Name (optional)", name, { name = it }, "e.g. My provider", KeyboardType.Text, ImeAction.Done) { focus.clearFocus() }

            Text(if (more) "Fewer options  \u25B4" else "More options  \u25BE", color = Th.accent, fontSize = fsp(1f), fontWeight = FontWeight.Bold,
                modifier = Modifier.clickable { more = !more }.padding(vertical = fs * 0.3f))
            if (more) {
                TField("Own TV guide links (optional)", epg, { epg = it }, "XMLTV address; a space between several", KeyboardType.Uri, ImeAction.Done) { focus.clearFocus() }
                Text("Fetch the channel list again", color = Th.muted, fontSize = fsp(0.85f))
                Row(horizontalArrangement = Arrangement.spacedBy(fs * 0.4f)) {
                    T_REFRESH.forEach { (k, label) ->
                        val on = refresh == k
                        Box(Modifier.weight(1f).height(fs * 2.8f).clip(shape).background(if (on) Th.accent else Th.field)
                            .border(1.dp, if (on) Th.accent else Th.line, shape).clickable { refresh = k }, contentAlignment = Alignment.Center) {
                            Text(label, color = if (on) Th.bg else Th.text, fontSize = fsp(0.8f), fontWeight = if (on) FontWeight.Bold else FontWeight.Normal, maxLines = 1)
                        }
                    }
                }
            }
            Spacer(Modifier.height(fs))
        }
        // the button and its message stay in view above the keyboard
        Column(Modifier.fillMaxWidth().padding(horizontal = fs * 1.2f, vertical = fs * 0.7f), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
            if (m.setupMsg.isNotEmpty()) Text(m.setupMsg, color = if (m.setupBusy) Th.muted else Th.warn, fontSize = fsp(0.95f))
            TButton(if (m.setupBusy) "Checking\u2026" else if (edit != null) "Check and save" else "Sign in and save", true, Modifier.fillMaxWidth().widthIn(max = fs * 44f)) { submit() }
        }
    }
}

@Composable
private fun TField(label: String, value: String, onChange: (String) -> Unit, hint: String, type: KeyboardType, ime: ImeAction,
                   secret: Boolean = false, trailing: String = "", onTrailing: () -> Unit = {}, go: () -> Unit) {
    val fs = LocalFs.current
    val shape = RoundedCornerShape(fs * Th.cr * 0.5f)
    Column(verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
        Text(label, color = Th.muted, fontSize = fsp(0.85f))
        Row(Modifier.fillMaxWidth().height(fs * 3.4f).clip(shape).background(Th.field).border(1.dp, Th.line, shape).padding(horizontal = fs * 0.9f), verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.weight(1f), contentAlignment = Alignment.CenterStart) {
                BasicTextField(value, onChange, singleLine = true, modifier = Modifier.fillMaxWidth(),
                    textStyle = TextStyle(color = Th.text, fontSize = fsp(1.1f)), cursorBrush = SolidColor(Th.accent),
                    visualTransformation = if (secret) PasswordVisualTransformation() else VisualTransformation.None,
                    keyboardOptions = KeyboardOptions(imeAction = ime, keyboardType = type, autoCorrect = false),
                    keyboardActions = KeyboardActions(onNext = { go() }, onDone = { go() }))
                if (value.isEmpty() && hint.isNotEmpty()) Text(hint, color = Th.faint, fontSize = fsp(1.0f), maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            if (trailing.isNotEmpty()) Text(trailing, color = Th.accent, fontSize = fsp(0.9f), fontWeight = FontWeight.Bold, modifier = Modifier.clickable { onTrailing() }.padding(start = fs * 0.6f, top = fs * 0.5f, bottom = fs * 0.5f))
        }
    }
}
