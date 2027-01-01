package app.armchair.tv

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.border
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInParent
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.*
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

/** kind: choice, toggle, page (opens [to]), action (asks twice if [confirm]), text (Enter types a value), head (a heading, not selectable). */
private class SRow(
    val id: String, val label: String, val help: String, val kind: String, val value: String = "",
    val confirm: Boolean = false, val to: String = "", val step: (Int) -> Unit = {}, val act: () -> Unit = {},
    /** For a choice: every option (value to label), the current value and how to set one; the touch layout offers them as a list. */
    val options: List<Pair<String, String>> = emptyList(), val optValue: String = "", val pick: ((String) -> Unit)? = null,
)

/** Every page: id to (parent, title, help). Same tree as the desktop app's Settings. */
private val PAGE_INFO = mapOf(
    "appearance" to Triple("", "Appearance", "Theme, colours, font, style and layout"),
    "custom" to Triple("appearance", "Custom Theme", "Make a theme from your own colours"),
    "playback" to Triple("", "Playback", "The player screen, skipping and where playback starts"),
    "picture" to Triple("", "Picture & Sound", "Video, audio and subtitles"),
    "video" to Triple("picture", "Video", "Aspect ratio and frame rate"),
    "audio" to Triple("picture", "Audio", "Language"),
    "subtitles" to Triple("picture", "Subtitles", "Language and size"),
    "live" to Triple("", "Live TV", "Streaming, rewind, recording, channels and the guide"),
    "streaming" to Triple("live", "Streaming and Rewind", "Stream format, buffer and live preview"),
    "recording" to Triple("live", "Recording", "Where recordings go and when they stop"),
    "channels" to Triple("live", "Channels", "Names, order, favourites and groups"),
    "groups" to Triple("channels", "Show or hide groups", "Choose which groups appear in the list"),
    "guide" to Triple("live", "Guide", "Programme times and the guide's data"),
    "movies" to Triple("", "Movies & Shows", "Posters or list, sizes, and how names are tidied"),
    "playlists" to Triple("", "Playlists", "Your playlists, account and library check"),
    "privacy" to Triple("", "Privacy", "Private viewing, recommendations and clearing your history"),
    "system" to Triple("", "System", "Exiting and menu sounds"),
)

@Composable
fun SettingsScreen(m: AppModel) = WithFs {
    val fs = LocalFs.current
    val ctx = androidx.compose.ui.platform.LocalContext.current
    val appVersion = remember { try { ctx.packageManager.getPackageInfo(ctx.packageName, 0).versionName ?: "" } catch (_: Exception) { "" } }
    var page by m::settingsPage
    var cur by remember { mutableIntStateOf(0) }
    var armed by remember { mutableStateOf(false) }
    val fr = remember { FocusRequester() }
    var editing by remember { mutableStateOf<String?>(null) }     // the id of the text setting being typed
    var draft by remember { mutableStateOf("") }
    val editFr = remember { FocusRequester() }
    val keyboard = androidx.compose.ui.platform.LocalSoftwareKeyboardController.current
    LaunchedEffect(editing, m.updPhase.isEmpty()) { try { if (editing != null) editFr.requestFocus() else fr.requestFocus() } catch (_: Exception) { } }
    // Back while typing, including once the keyboard has been closed (the box has lost focus by then and the key would go on to the app): cancel the entry
    BackHandler(enabled = editing != null) { editing = null }

    fun opt(id: String, label: String, help: String, key: String, d: String, opts: List<Pair<String, String>>, after: () -> Unit = {}) =
        SRow(id, label, help, "choice", m.uiLabel(key, d, opts), step = { m.cycleUi(key, d, opts, it); after() },
            options = opts, optValue = m.ui(key, d), pick = { v -> m.setUi(key, v); after() })
    /** A custom-theme colour: the first change starts from the current theme, then the custom theme takes over. */
    fun copt(key: String, label: String, help: String, opts: List<Pair<String, String>>, d: String) =
        m.ui(key, d).let { v ->
            val all = if (v.startsWith("@")) listOf(v to ((THEMES.firstOrNull { t -> t.id == v.drop(1) }?.name ?: "Theme") + " theme")) + opts else opts
            SRow(key, label, help, "choice", all.firstOrNull { it.first == v }?.second ?: v,
                step = { m.adoptCustom(); m.cycleUi(key, d, all, it); m.setUi("usecustom", "on") },
                options = all, optValue = v, pick = { x -> m.adoptCustom(); m.setUi(key, x); m.setUi("usecustom", "on") })
        }
    fun head(t: String) = SRow("#$t", t, "", "head")
    fun pg(id: String, help: String = "") = SRow(">$id", PAGE_INFO.getValue(id).second, help.ifEmpty { PAGE_INFO.getValue(id).third }, "page", to = id)

    // read in the background, once per visit and change: asking the folder and the disk on the main thread holds the remote up
    val recInfo by produceState("" to "", page, m.ui("recpath", ""), m.recFiles.size) {
        value = if (page == "recording") kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) { try { Recorder.dir(m).let { it.absolutePath to freeSpace(it) } } catch (_: Exception) { "" to "" } } else "" to ""
    }

    /** Settings that only make sense with a remote on a TV or box: left out of the list on a phone or tablet. */
    val touchHidden = setOf("layoutstyle", "menu", "previewsize", "previewside", "uitrans",
        "hudsecs", "skip", "fps", "videoview", "passthrough", "adecoder",
        "buffer", "preview", "udpproxy", "epgextra", "checkepg", "guidespan", "rowtitles", "guidelite", "rowlist", "pins",
        "backexit", "backplay", "navsound", "navvol", "keepon",
        "vodview", "listrows", "listtext", "listwidth", "poster")
    fun rawRows(): List<SRow> = when (page) {
        "" -> listOf(pg("appearance"), pg("playback"), pg("picture"), pg("live"), pg("movies"), pg("playlists"), pg("privacy"), pg("system"))
        "privacy" -> listOf(
            head("Private viewing"),
            opt("private", "Private viewing", "Until the app closes, nothing you watch is kept: no Recently watched, no resume points.", "private", "off", ONOFF),
            opt("privfav", "Favourites in private viewing", "Show Favourites under Movies and Shows during private viewing. Off hides it until private viewing ends.", "privfav", "off", ONOFF),
            opt("privcont", "Continue watching in private viewing", "Show Continue watching under Movies and Shows during private viewing (nothing new is added to it). Off hides it until private viewing ends.", "privcont", "off", ONOFF),
            head("Recommendations"),
            opt("recommend", "Recommendations", "A \"Recommended for you\" list in Movies and Shows, worked out on this device from what you watch. Off, or in private viewing, nothing is learned or shown.", "recommend", "on", ONOFF),
            opt("recrating", "Suggest only rated", "Recommended for you leaves out titles the provider rates below this (IMDb's rating, when IMDb ratings are on). Titles with no rating still show.", "recrating", "7", RECRATING_OPTS),
            head("Searches"),
            opt("savesearch", "Remember previous searches", "Search lists your last searches while its box is empty. Off keeps none and clears the list. Private viewing switches it off while it lasts, and it goes back afterwards.", "savesearch", "on", ONOFF) { if (m.ui("savesearch", "on") == "off") m.clearSearches() },
            SRow("clearsearch", "Clear previous searches", "OK twice empties the list of previous searches shown in Search.", "action", if (m.recentSearches.isEmpty()) "None saved" else "${m.recentSearches.size} saved", confirm = true, act = { m.clearSearches() }),
            head("History"),
            SRow("recents", "Clear recent history", "Left / Right: how far back. OK twice clears it. Recently watched, Continue watching, resume points and what Recommended learned go (with Everything, previous searches too).", "rangeact",
                m.clearNote.ifEmpty { m.uiLabel("histrange", "86400", HISTRANGE_OPTS) }, confirm = true,
                step = { m.clearNote = ""; m.cycleUi("histrange", "86400", HISTRANGE_OPTS, it) }, act = { m.clearRecentsSince(m.ui("histrange", "86400").toLong()) }))
        "system" -> listOf(
            head("Exiting"),
            opt("backexit", "Back at the main menu", "Lets the Back button close the app from the left-most menu.", "backexit", "once", BACK_OPTS),
            opt("backplay", "Back with a channel in the preview", "Back at the main menu while a channel plays in the preview. Returns to full screen: the channel fills the screen again, and the setting above applies only when nothing is playing. Same as above: the setting above applies either way.", "backplay", "full", BACKPLAY_OPTS),
            head("Interface"),
            opt("touchsize", "Touch size", "How big text, posters and buttons are on a phone or tablet.", "touchsize", "normal", TOUCHSIZE_OPTS),
            opt("interface", "Interface", "Automatic picks the TV and remote layout on a TV or box, and the touch layout on a phone or tablet. Choose one to force it.", "interface", "auto", IFACE_OPTS),
            head("Screen"),
            opt("keepon", "Stop the screensaver", "On keeps the TV from starting its screensaver or going to sleep while the app is open, on every screen. Off lets it, except while something plays.", "keepon", "on", ONOFF),
            head("Sounds"),
            opt("navsound", "Menu sounds", "A soft thock as you move through lists and menus. Not while a video fills the screen.", "navsound", "on", ONOFF),
            opt("navvol", "Menu sound volume", "How loud the menu sounds are.", "navvol", "normal", NAVVOL_OPTS),
            head("Backup"),
            opt("exportkey", "Include the TMDB key in the export", "Off keeps your API key out of the file, so it is safe to share. On saves it in plain text.", "exportkey", "off", ONOFF),
            SRow("exportset", "Export settings", "Saves your settings to a file. Playlists, logins and history are not included. Enter saves.", "action", m.backupNote.takeIf { it.startsWith("Saved") || it.startsWith("Couldn't") }.orEmpty(), act = { m.exportSettings() }),
            SRow("importset", "Import settings", "Reads the settings file saved by Export and applies it. Playlists and history are left as they are. Enter imports.", "action", m.backupNote.takeIf { !it.startsWith("Saved") && !it.startsWith("Couldn't") }.orEmpty(), confirm = true, act = { m.importSettings() }),
            head("Start again"),
            SRow("_reset", "Reset all settings", "Puts every setting back to how a new install has it. Playlists, favourites, history and recordings are kept.", "action", confirm = true, act = { m.resetSettings() }),
            SRow("_wipe", "Reset everything", "Erases all settings, playlists, favourites, history and saved lists, then restarts the app as new. Recordings are kept.", "action", confirm = true, act = { m.resetEverything() }),
            head("Updates"),
            opt("updates", "Look for updates", "Asks GitHub once a day, when the app starts, whether a newer version is out, and offers it. Nothing else is sent. Off: it never asks unless you choose Check now.", "updates", "on", ONOFF),
            SRow("updatecheck", "Check for updates now", "Asks GitHub now. If there is a newer version you can install it from here. Enter checks.", "action", m.updateNote.ifEmpty { "Version $appVersion" }, act = { m.checkForUpdate(true) }),
            head("About"),
            SRow("version", "Version", "ArmchairIPTV for Android TV. Quote this when reporting a problem.", "info", appVersion))
        "movies" -> listOf(
            head("Layout"),
            opt("vodview", "View", "A grid of posters, or a list with the artwork shown beside it.", "vodview", "posters", VODVIEW_OPTS),
            *(if (m.ui("vodview", "posters") == "list") arrayOf(
                opt("listrows", "Row size", "How tall each row of the list is; its artwork follows.", "listrows", "normal", LISTROW_OPTS),
                opt("listtext", "Text size", "The size of the titles in the list.", "listtext", "normal", LISTTEXT_OPTS),
                opt("listwidth", "List width", "How much of the screen the list takes; the details sit beside it. Full width hides them.", "listwidth", "normal", LISTWIDTH_OPTS))
            else arrayOf(
                opt("poster", "Poster size", "Smaller posters fit more across and more rows on the screen.", "poster", "large", POSTERS))),   // grid or list: the view, then that view's own rows
            head("Order"),
            opt("vodgroups", "Group order", "The order of the groups in Movies and Shows.", "vodgroups", "provider", VODGROUP_OPTS),
            head("Names"),
            SRow("vodprefixes", "Remove from movie and show names", "Your own list, separated by commas (AMZ, NF, EN -). Each comes off the start or the end of a title. Begin an entry with re: for a pattern. Only what is shown changes. Enter to type.", "text",
                m.ui("vodprefixes", "").ifBlank { "None" }),
            head("Film and show pages"),
            opt("movieinfo", "Film information page", "Enter on a film opens a page with its poster, details and a Play button. Off plays it straight away.", "movieinfo", "on", ONOFF),
            opt("trailers", "Trailers", "A Watch trailer button when there is a trailer to show. Trailers play from YouTube in the YouTube app on this device. Provider's only skips the YouTube search for titles the provider has no trailer for.", "trailers", "on", TRAILER_OPTS),
            head("Extra details (TMDB)"),
            opt("tmdb", "TMDB details", "Fills in what the provider leaves out: episode descriptions and pictures, plot, cast, director and rating. Needs your own free TMDB API key (themoviedb.org > Settings > API).", "tmdb", "off", ONOFF),
            *(if (m.ui("tmdb", "off") == "on") arrayOf(
                SRow("tmdbkey", "TMDB API key", "The v3 key from your TMDB account. Enter to type.", "text",
                    m.ui("tmdbkey", "").let { k -> if (k.length > 8) "\u2022".repeat(8) + k.takeLast(4) else if (k.isNotEmpty()) "Set" else "None" }),
                SRow("tmdbtest", "Check the TMDB key", "Asks TMDB whether the key works. Enter checks.", "action",
                    m.tmdbNote.ifEmpty { if (m.tmdbKey().isEmpty()) "Enter a key first" else "Not checked yet" }, act = { m.checkTmdb() }),
                opt("tmdbmode", "When TMDB and the provider differ", "Fill the gaps only adds what is missing. Prefer TMDB replaces descriptions, titles and pictures.", "tmdbmode", "fill", Tmdb.MODES),
                opt("tmdbeps", "TMDB for episodes", "Episode titles, descriptions, pictures, lengths and air dates.", "tmdbeps", "on", ONOFF),
                opt("tmdbinfo", "TMDB for movies and shows", "Plot, cast, director, genre, rating and backdrop.", "tmdbinfo", "on", ONOFF),
                opt("tmdblang", "TMDB language", "The language TMDB answers in. Changing it asks again for each title.", "tmdblang", "en-GB", Tmdb.LANGS))
            else emptyArray<SRow>()),
            head("IMDb ratings"),
            opt("imdb", "IMDb ratings", "Shows IMDb's rating instead of the provider's, on the posters and on a film's or show's page. The provider's rating is never shown; a title that cannot be matched to IMDb shows none. When switched on, the app downloads IMDb's free ratings and title lists (a large download, read as it arrives; only a few tens of MB are kept) and matches titles by name and year on this device, so ratings appear at once. Needs TMDB switched on with its key (above): titles the list cannot place are asked of TMDB once and remembered. Renewed monthly; IMDb allows it for personal, non-commercial use.", "imdb", "off", ONOFF),
            *(if (m.ui("imdb", "off") == "on") arrayOf(
                SRow("imdbupdate", "Update the IMDb ratings", "Downloads IMDb's ratings and title lists now. Enter updates.", "action", m.imdbStatus(), act = { m.imdbMaybeUpdate(true) }))
            else emptyArray<SRow>()))
        "live" -> listOf(pg("streaming"), pg("recording"), pg("channels"), pg("guide"))
        "playlists" -> listOf(
            head("Playlist"),
            SRow("pl", "Playlists", "Add, switch, edit or remove playlists. Enter opens them.", "action", m.playlists.firstOrNull { it.id == m.activeId }?.name.orEmpty(), act = { m.playlistsOpen = true }),
            SRow("account", "Account", m.accountText.ifEmpty { "Status, expiry and connections. Enter checks." }, "action", m.accountText, act = { m.checkAccount() }),
            SRow("contents", "Contents", "How many channels, movies and shows the selected playlist holds, counted when it was last loaded.", "info", m.contentsText().ifEmpty { "Counted once the playlist has loaded" }),
            SRow("library", "Library check", m.libraryText.ifEmpty { "Counts what the provider lists, and what search could miss. Enter runs it." }, "action",
                if (m.libraryText.isEmpty()) "" else if (m.libraryText.startsWith("Checking")) m.libraryText else "Done (details on the right)", act = { m.checkLibrary() }),
            SRow("reload", "Reload the channel list", "Fetch the channels from the provider again.", "action", act = { m.settingsOpen = false; m.reloadPlaylist() }),
            head("UDP proxy"),
            SRow("udpproxy", "UDP proxy", "For streams that start udp:// or rtp://: the address of a udpxy proxy on your network (192.168.1.2:4022). Takes effect when a channel starts. Enter to type.", "text",
                m.ui("udpproxy", "").ifBlank { "None" }),
            head("Identify as"),
            opt("ua", "Identify as", "What the app tells your provider it is. Some providers only accept certain players.", "ua", "default", UA_OPTS))
        "appearance" -> listOf(
            head("Theme"),
            opt("theme", "Theme", "The colours of every screen.", "theme", "rose", THEME_OPTS),
            opt("themeshade", "Theme variant", "The same theme darker or lighter, or in its light or dark version. High contrast and Custom ignore it.", "themeshade", "std", SHADE_OPTS),
            SRow(">custom", "Custom Theme", "Make a theme from your own colours. Enter opens it.", "page", if (m.ui("usecustom", "off") == "on") "On" else "", to = "custom"),
            opt("appicon", "App icon colour", "The colour of the app's icon and Fire TV banner. Follow the theme matches your accent colour. The home screen updates after you leave the app.", "appicon", "theme", ICON_OPTS),
            head("Layout"),
            opt("layoutstyle", "Layout style", "Classic: preview, details and the guide. Cinema: a big preview. Channel list: now and next, no timeline. Guide only: no preview. Custom: you choose the menu size, preview size and side.", "layoutstyle", "classic", STYLE_OPTS, after = { Th.styleId = m.ui("layoutstyle", "classic") }),
            *(if (Th.styleId == "custom") arrayOf(
                opt("menu", "Menu size", "Buttons, text and the guide's rows: smaller fits more, Large reads from the sofa.", "menu", "normal", MENU_OPTS),
                opt("previewsize", "Preview size", "How much of the screen the live preview takes.", "previewsize", "auto", PREVIEW_OPTS),
                opt("previewside", "Preview side", "Which side the preview sits on.", "previewside", "left", SIDE_OPTS)) else emptyArray<SRow>()),
            head("Font and Corners"),
            opt("font", "Font", "The typeface used everywhere.", "font", "default", FONT_OPTS),
            opt("corners", "Corners", "How rounded the buttons, rows and panels are.", "corners", "soft", CORNERS),
            head("Motion and Clock"),
            opt("uitrans", "Interface transparency", "How much of the player's menus and shading lets the picture show through. Off is solid.", "uitrans", "0", UITRANS_OPTS),
            opt("motion", "Animations", "On: panels glide in and out, titles scroll, screens fade and zoom in. Light: quick slides and fades only (easy on a slow TV, the default on small boxes). Off: nothing moves.", "motion", if (Th.lowEnd) "light" else "on", MOTION_OPTS),
            SRow("clock", "Clock", "How times are written in the guide and the player.", "choice", if (clock24) "24-hour (18:30)" else "12-hour (6:30 PM)", step = { m.toggleClock() }))
        "custom" -> listOf(
            SRow("usecustom", "Use the custom theme", "Starts from the theme you have now, so nothing changes until you change a colour. Off goes back to the theme you had.", "choice",
                m.uiLabel("usecustom", "off", ONOFF), step = { if (m.ui("usecustom", "off") != "on") m.adoptCustom(); m.cycleUi("usecustom", "off", ONOFF, it) }),
            copt("cbg", "Background", "The main background.", C_BG, "#121214"),
            copt("ctext", "Text", "Keep it far from the background in brightness so it stays readable.", C_TEXT, "#ececf0"),
            copt("csurface", "Menus and rows", "Menu rows, panels and cards. Automatic works it out from the background.", C_SURFACE, "auto"),
            copt("caccent", "Highlight", "The selected row and the accents.", C_ACCENT, "#4c8dff"),
            SRow("creset", "Reset custom theme", "Turns the custom theme off and forgets its colours. Next time it starts from the theme you are using then.", "action", confirm = true, act = { m.resetCustom() }))
        "recording" -> listOf(
            head("Where recordings go"),
            SRow("recpick", "Choose a folder", "Browse the device's folders and save recordings in one of them. The app needs access to files for this. A folder you choose is not removed when the app is uninstalled.", "action",
                m.pickNote.ifEmpty { m.ui("recpath", "").ifEmpty { "Not chosen yet" } }, act = { m.openFolderPick() }),
            SRow("recfolder", "Folder", recInfo.first, "info", recInfo.first.ifEmpty { "Reading…" }),
            SRow("recfree", "Free space", "How much room is left where recordings are saved.", "info", recInfo.second.ifEmpty { "Reading…" }),
            head("Recording"),
            opt("reclimit", "Stop recordings after", "A recording stops by itself after this long.", "reclimit", "off", RECLIMIT_OPTS),
            opt("prerec", "Start from the picture", "A recording begins at the moment on screen, not a few seconds later. Keeps up to 40 MB of each live channel. Applies from the next channel.", "prerec", m.prerecDefault, ONOFF),
            SRow("recdelall", "Delete all recordings", "Removes every recording on every storage.", "action", "${m.recFiles.size}", confirm = true, act = { m.recFiles.toList().forEach { m.deleteRec(it) } }))
        "playback" -> listOf(
            head("Player Screen"),
            opt("hudsecs", "Controls stay up for", "How long the controls and info bar show before they hide.", "hudsecs", "4", HUD_OPTS),
            opt("histdelay", "Add to Recently watched after", "A channel you only pass through is not counted as watched.", "histdelay", "5", HIST_OPTS),
            head("Skipping"),
            opt("skip", "Skip step: Left and Right", "How far the arrow keys and the seek bar jump. Holding the key goes further.", "skip", "10", SKIPSTEP_OPTS),
            opt("skipbtn", "Skip step: rewind and forward", "How far the rewind and fast-forward buttons jump.", "skipbtn", "10", SKIPSTEP_OPTS),
            head("Starting"),
            SRow("resume", "Play the last channel on start", "Starts the channel you were last watching when the app opens.", "toggle",
                if (m.autoResume) "On" else "Off", step = { m.toggleAutoResume(!m.autoResume) }))
        "streaming" -> listOf(
            opt("stream", "Live stream format", "ts is smoother for most providers; HLS suits others. Applies from the next channel.", "stream", "m3u8", STREAM_OPTS),
            opt("buffer", "Network buffer", "A longer buffer rides out a poor connection but starts later.", "buffer", "15", BUFFER_OPTS),
            opt("rewind", "Rewind live channels", "Keeps the last part of a live channel on the box so you can pause and rewind it, even without catch-up. Only for HLS (.m3u8) channels, so set the stream format above to m3u8. Uses storage: about 3 GB an hour for HD. Applies from the next channel.", "rewind", "off", REWIND_OPTS),
            opt("reconnect", "Auto-reconnect live streams", "Carries on when the provider drops the connection.", "reconnect", "on", ONOFF),
            opt("preview", "Live preview", "Play the selected channel in the small picture. Uses a second connection, which some providers don't allow, and a second video decoder, which can make the list lag on a small box (turn it off there if it does).", "preview", m.previewDefault, ONOFF))
        "picture" -> listOf(pg("video"), pg("audio"), pg("subtitles"))
        "video" -> listOf(
            opt("aspect", "Aspect ratio", "How the picture fills the screen.", "aspect", "fit", ASPECT_OPTS),
            opt("decoder", "Video decoding", "Auto uses the TV's hardware decoder and falls back to software. Prefer software can fix green or garbled pictures on some boxes. Applies from the next channel. Deinterlacing and HDR conversion are done by the TV's own decoder and can't be switched here.", "decoder", "auto", DECODER_OPTS),
            opt("videoview", "Video surface", "How the picture is drawn on the screen, and so how the preview grows to full screen and shrinks back. Texture always fills the screen and follows that animation. Direct is lighter, and needed for Match refresh rate, but on some devices the picture stays small in the corner after it grows. Automatic uses Texture, except on small boxes (it is too heavy for them) and with Match refresh rate on. Applies from the next channel.", "videoview", "auto", VIEW_OPTS),
            opt("fps", "Match refresh rate", "Switches the TV to the video's own rate (24, 25, 50 Hz...) while it plays. Needs a TV that offers those rates.", "fps", "off", FPS_OPTS))
        "audio" -> listOf(
            opt("alang", "Preferred audio language", "Applies from the next stream.", "alang", "", LANGS),
            opt("normalise", "Volume levelling", "Lifts quiet programmes so they match loud ones. Switched off while pass-through is on. Applies from the next channel.", "normalise", "off", NORMALISE_OPTS),
            opt("adecoder", "Audio decoding", "Auto uses the TV's audio decoder first. Prefer software uses FFmpeg first, which can play formats a TV's own decoder gets wrong (the TV's decoder stays as the fallback). Applies from the next channel.", "adecoder", "auto", ADECODER_OPTS),
            opt("passthrough", "Audio pass-through", "Sends surround sound (AC-3, E-AC-3, DTS...) to your receiver untouched, if the TV or receiver reports it can take it. Applies from the next channel.", "passthrough", "off", PASSTHROUGH_OPTS),
            opt("surround", "Pick the surround track", "When a stream has several audio tracks, start on the one with the most channels (5.1 over stereo). Applies from the next channel.", "surround", "off", ONOFF))
        "subtitles" -> listOf(
            opt("subs", "Subtitles", "On uses the stream's default; Off shows none unless you pick one in the player.", "subs", "on", ONOFF),
            opt("slang", "Preferred subtitle language", "Shows subtitles in this language when a stream has them.", "slang", "", SLANGS),
            opt("slang2", "Fallback subtitle language", "Used when the preferred language isn't there.", "slang2", "", SLANGS),
            opt("subsize", "Subtitle size", "How large subtitles are. 100% is sized for a TV across the room.", "subsize", "100", SUBSIZE_OPTS),
            opt("subpos", "Subtitle height", "How far up from the bottom edge they sit. Raise it if a TV crops the picture edges.", "subpos", "low", SUBPOS_OPTS),
            opt("subcolour", "Subtitle colour", "The colour of the text.", "subcolour", "white", SUBCOLOUR_OPTS),
            opt("subbox", "Dark box behind subtitles", "Easier to read over a bright picture.", "subbox", "off", ONOFF))
        "channels" -> listOf(
            head("Names and Order"),
            SRow("clean", "Remove from channel names", "Your own list, separated by commas (UK:, |US|, HD, FHD). Each comes off the start or the end of a channel name. Begin an entry with re: for a pattern. Only what is shown changes. Enter to type.", "text",
                parsePrefixes(m.ui("clean", "")).joinToString(", ").ifBlank { "None" }),
            opt("sortby", "Sort", "How channels and groups are ordered: the provider's order, or A to Z. With channel groups on, a third choice puts the biggest groups first. Favourites and Recently watched keep your own order.", "sortby", "playlist",
                if (m.ui("groupby", "off") != "off") SORTBY_GROUPED_OPTS else SORTBY_OPTS),
            opt("favfirst", "Favourites first", "Channels you have favourited lead their group.", "favfirst", "off", ONOFF),
            SRow(">groups", "Show or hide groups", "Choose which groups appear in the list.", "page", if (m.hidden.isEmpty()) "All shown" else "${m.hidden.size} hidden", to = "groups"),
            head("Favourites"),
            SRow("favscreen", "Manage favourites", "Make lists (Sport, Kids...), put channels in order, move or remove several at once. Enter opens it.", "action", act = { m.favScreenOpen = true }),
            SRow("favs", "Clear favourites", "Remove every favourite channel.", "action", "${m.favs.size}", confirm = true, act = { m.clearFavs() }),
            head("Channel Groups"),
            opt("groupby", "Channel groups", "By country (UK|, US|...), by content (Sports, Movies...) or the provider's own list. TV only.", "groupby", "off", GROUPBY_OPTS),
            *(if (m.ui("groupby", "off") != "off") arrayOf(
            SRow("pins", "Pinned groups", "Press F (or Menu) on a group in the list to pin it. OK here clears them.", "action", if (m.pinned().isEmpty()) "none" else "${m.pinned().size}", act = { m.clearPins() })) else emptyArray<SRow>()),
            opt("favrow", "Favourites group", "Shows a Favourites group at the top of the channel list. On by default.", "favrow", "on", ONOFF),
            opt("recentrow", "Recently watched group", "A group of the channels you watched lately, in the channel list. Off by default.", "recentrow", "off", ONOFF),
            head("Logos"),
            opt("logosprio", "Logos come from", "Which logo wins when both the playlist and your folder have one for a channel.", "logosprio", "playlist", LOGOPRIO_OPTS) { m.reclean() },
            SRow("logosdir", "Logos folder", "A folder of pictures named like the channels (BBC One.png). Subfolders are read too. Empty means the app's own folder, Android/data/app.armchair.tv/files/logos on the TV's storage. Enter to type a path.", "text",
                m.ui("logosdir", "").ifBlank { "App folder" }),
            opt("logosfuzzy", "Inexact matching for logo files", "Also matches names with HD, 4K or a country prefix, and file names the channel name contains.", "logosfuzzy", "off", ONOFF) { m.reclean() },
            SRow("clearlogos", "Clear the picture cache", "Throws away the logos and posters kept on disk; they are fetched again as you browse.", "action", act = { m.clearPictures() }))
        "groups" -> listOf(SRow("_all", "Show all groups", "Bring back every hidden group.", "action", act = { m.showAllGroups() })) +
            m.groups.map { g -> SRow("g:$g", g, "Show or hide this group.", "toggle", if (g in m.hidden) "Hidden" else "Shown", step = { m.toggleHidden(g) }) }
        "guide" -> listOf(
            head("What it shows"),
            opt("guidespan", "Guide length", "How much time the guide shows across the screen. A shorter guide is lighter to draw (Automatic uses 1.5 hours on small boxes and 2.5 hours elsewhere).", "guidespan", "auto", GUIDESPAN_OPTS),
            opt("rowtitles", "Programme titles", "Show the programme names in the guide on every row, or only on the chosen row (lighter to draw). Automatic shows them everywhere except on small boxes.", "rowtitles", "auto", ROWTITLES_OPTS),
            opt("guidelite", "Guide while browsing groups", "While you move through the groups, each row is drawn for the visible hours only, with no selection inside it; the full guide fills in when you move into the channel list. Lighter on a slow box (Automatic turns it on for small boxes only).", "guidelite", "auto", GUIDELITE_OPTS),
            opt("rowlist", "Channel list drawing", "How the channel list is drawn. Android views are lighter and smoother on a small box such as a Fire TV Stick; Compose is the original. Automatic picks views on small boxes.", "rowlist", "auto", ROWLIST_OPTS),
            head("Updating"),
            SRow("hours", "Update the guide", "How old the guide may get before it is fetched again. One that is due downloads while the start-up screen shows.", "choice",
                if (m.guideHours == 0) "Every time the app starts" else "When it is ${m.guideHours} hours old", step = { m.stepGuideHours(it) }),
            SRow("now", "Refresh guide now", "Asks the provider for the guide again.", "action", m.epgStatus, act = { m.refreshGuide() }),
            SRow("clearepg", "Clear EPG cache", "Throws away the guide kept on disk, then fetches it again.", "action", m.epgStatus, act = { m.clearGuideCache() }),
            head("Extra guide links"),
            SRow("epgextra", "Extra guide links", "More XMLTV guide links used beside the playlist's own, for every playlist. Put a space between links. Applies when the guide next loads. Enter to type.", "text",
                splitGuideUrls(m.ui("epgextra", "")).let { if (it.isEmpty()) "None" else "${it.size} added" }),
            SRow("checkepg", "Check extra guide links", "Asks each link above whether it answers with a guide, without downloading all of it.", "action", m.epgCheckText, act = { m.checkGuideLinks() }),
            head("Times"),
            opt("epgshift", "Guide times", "Set this by hand if programmes show at the wrong time.", "epgshift", "0", SHIFT_OPTS) { m.reshiftGuide() },
            head("History and memory"),
            opt("epgdays", "Past programmes kept", "How far back the guide reaches, for the catch-up lists. More days use more memory, which a small stick may not have.", "epgdays", "0", EPGDAYS_OPTS) { m.reshiftGuide() },
            opt("epgdesc", "Keep programme descriptions", "Off keeps the titles and times only, which uses much less memory with a big guide. Shown beside the preview, and in full with Info.", "epgdesc", "on", ONOFF) { m.reshiftGuide() })
        else -> emptyList()
    }
    fun rows(): List<SRow> {
        val all = rawRows()
        if (!Th.touch) return all.filter { it.id != "touchsize" }
        val kept = all.filter { it.id !in touchHidden && it.id != "#UDP proxy" && it.id != "#Exiting" && it.id != "#Sounds" && it.id != "#Extra guide links" }
        // a heading with nothing under it goes too
        return kept.filterIndexed { i, r -> r.kind != "head" || kept.getOrNull(i + 1).let { n -> n != null && n.kind != "head" } }
    }
    val list = rows()
    fun selectable(i: Int) = list.getOrNull(i)?.kind.let { it != null && it != "head" }
    fun firstSel() = list.indices.firstOrNull { selectable(it) } ?: 0
    fun move(d: Int, wrap: Boolean = false) {
        var i = cur + d
        while (i in list.indices && !selectable(i)) i += d
        if (i in list.indices) cur = i
        else if (wrap) cur = if (d < 0) list.indices.lastOrNull { selectable(it) } ?: cur else firstSel()   // past the top comes round to the bottom, and back
        armed = false
    }
    if (cur !in list.indices || !selectable(cur)) cur = firstSel()
    val info = PAGE_INFO[page]
    val title = if (page == "") "Settings" else info?.second.orEmpty()
    val sub = if (page == "") "" else info?.third.orEmpty()
    fun go(to: String) { page = to; cur = 0; armed = false }
    fun back() {
        val parent = info?.first
        if (page == "") { m.settingsOpen = false; return }
        val from = page
        page = parent.orEmpty()
        cur = rows().indexOfFirst { it.id == ">$from" }.coerceAtLeast(0)
        armed = false
    }
    fun activate() {
        val r = list.getOrNull(cur) ?: return
        if (r.kind == "head") return
        if (r.kind == "page") { go(r.to); return }
        if (r.confirm) { if (!armed) { armed = true; return }; armed = false; r.act(); return }
        if (r.kind == "text") { draft = if (r.id == "clean") parsePrefixes(m.ui(r.id, "")).joinToString(", ") else m.ui(r.id, ""); editing = r.id; return }
        when (r.kind) { "toggle", "choice" -> r.step(1); else -> r.act() }
    }

    if (Th.touch) BackHandler(enabled = editing == null) { back() }
    LaunchedEffect(page) { if (page == "playlists") m.checkAccount() }
    val ls = rememberLazyListState()
    LaunchedEffect(cur, page) {
        val vis = ls.layoutInfo.visibleItemsInfo
        if (vis.isEmpty() || cur < vis.first().index) ls.scrollToItem((cur - 1).coerceAtLeast(0))
        else if (cur > vis.last().index - 1) ls.scrollToItem((cur - vis.size + 2).coerceAtLeast(0))
    }

    BoxWithConstraints(
        Modifier.fillMaxSize().background(Th.bg).focusRequester(fr).focusable()
            .onPreviewKeyEvent { e ->
                if (editing != null) return@onPreviewKeyEvent false          // the text box is typing
                if (e.type != KeyEventType.KeyDown) return@onPreviewKeyEvent e.key == Key.DirectionCenter || e.key == Key.Enter
                when (e.key) {
                    Key.DirectionUp -> { move(-1, wrap = true); true }
                    Key.DirectionDown -> { move(1, wrap = true); true }
                    Key.PageUp -> { repeat(5) { move(-1) }; true }
                    Key.PageDown -> { repeat(5) { move(1) }; true }
                    Key.DirectionLeft -> { list.getOrNull(cur)?.let { if (it.kind == "choice" || it.kind == "toggle" || it.kind == "rangeact") it.step(-1) }; true }
                    Key.DirectionRight -> {
                        list.getOrNull(cur)?.let { if (it.kind == "choice" || it.kind == "toggle" || it.kind == "rangeact") it.step(1) else if (it.kind == "page") activate() }
                        true
                    }
                    Key.DirectionCenter, Key.Enter, Key.NumPadEnter -> { if (e.nativeKeyEvent.repeatCount == 0) activate(); true }
                    Key.Back, Key.Escape -> { back(); true }
                    else -> false
                }
            }
    ) {
        if (Th.touch) TouchSettingsView(list, title, sub, { back() }, { go(it) }, { r ->
            draft = if (r.id == "clean") parsePrefixes(m.ui(r.id, "")).joinToString(", ") else m.ui(r.id, ""); editing = r.id })
        else {
        val H = maxHeight
        var listY by remember { mutableIntStateOf(0) }   // where the first row of the list starts, so the help card can line up with it
        val gap = fs * 1.2f
        val cardW = fs * 18f
        val wide = maxWidth * 0.94f - gap - cardW >= fs * 24f
        val panelW = if (wide) minOf(fs * 40f, maxWidth * 0.94f - gap - cardW) else minOf(fs * 40f, maxWidth * 0.88f)
        val x0 = if (wide) (maxWidth - panelW - gap - cardW) / 2 else (maxWidth - panelW) / 2
        Column(Modifier.offset(x0, fs * 1.4f).width(panelW), verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
            Text((if (Th.touch) "\u2039  " else "") + title, color = Th.text, fontSize = fsp(1.9f), fontWeight = FontWeight.Bold,
                modifier = if (Th.touch) Modifier.clickable { back() } else Modifier)
            Box(Modifier.fillMaxWidth().height(fs * 1.3f)) {
                Text(sub, color = Th.muted, fontSize = fsp(0.85f), maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            Spacer(Modifier.height(fs * 0.3f))
            LazyColumn(Modifier.fillMaxWidth().height(H - fs * 8f).onGloballyPositioned { listY = it.positionInParent().y.toInt() }, state = ls, verticalArrangement = Arrangement.spacedBy(fs * 0.3f)) {
                itemsIndexed(list) { i, r ->
                    if (r.kind == "head") {
                        Text(r.label, color = Th.accent, fontSize = fsp(1.05f), fontWeight = FontWeight.Bold,
                            modifier = Modifier.padding(start = fs * 0.4f, top = fs * 0.6f, bottom = fs * 0.1f))
                        return@itemsIndexed
                    }
                    val here = i == cur
                    val ask = r.confirm && armed && here
                    val isPage = r.kind == "page"
                    Box(Modifier.fillMaxWidth().height(fs * 3.2f).clip(RoundedCornerShape(fs * Th.cr * 0.5f))
                        .background(if (ask) Th.warn else if (here) Th.accent else Th.surface)
                        .then(if (Th.touch) Modifier.clickable { if (cur != i) { cur = i; armed = false }; activate() } else Modifier),      // a tap does what OK does
                        contentAlignment = Alignment.CenterStart) {
                        val fg = if (here) Th.bg else Th.text
                        Column(Modifier.padding(start = fs * 1.2f, end = fs * 4.5f)) {
                            Text(if (ask) "Press OK again to ${if (r.id.startsWith("_")) "reset" else "confirm"}"
                                 else r.label + if (r.value.isEmpty()) "" else ":  ${r.value}",
                                color = fg, fontSize = fsp(1.25f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            if (!wide) Text(r.help, color = if (here) Th.bg else Th.muted, fontSize = fsp(0.85f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                        }
                        if (here && (r.kind == "choice" || r.kind == "toggle" || r.kind == "rangeact"))
                            Text("◀  ▶", color = Th.bg, fontSize = fsp(1f), modifier = Modifier.align(Alignment.CenterEnd).padding(end = fs * 1.2f))
                        if (isPage) Text("›", color = if (here) Th.bg else Th.faint, fontSize = fsp(1.6f), modifier = Modifier.align(Alignment.CenterEnd).padding(end = fs * 1.2f))
                    }
                }
            }
        }
        val c = list.getOrNull(cur)
        if (wide) Column(Modifier.offset(x0 + panelW + gap, fs * 1.4f + with(androidx.compose.ui.platform.LocalDensity.current) { listY.toDp() } + (if (list.firstOrNull()?.kind == "head") fs * 2.2f else 0.dp)).width(cardW), verticalArrangement = Arrangement.spacedBy(fs)) {
            if (c != null && c.kind != "head" && c.help.isNotEmpty()) Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(fs * Th.cr * 0.5f))
                .background(Th.surface).padding(fs * 0.9f), verticalArrangement = Arrangement.spacedBy(fs * 0.5f)) {
                Text(c.label, color = Th.text, fontSize = fsp(1.15f), fontWeight = FontWeight.Bold)
                Text(c.help, color = Th.muted, fontSize = fsp(0.95f))
            }
            if (c != null && c.id in VOD_ROWS) Box(Modifier.padding(top = fs)) { VodPicture(m) }          // the poster grid or the list, drawn
            else if (c != null && c.id in LAYOUT_ROWS) Box(Modifier.padding(top = fs)) { LayoutPicture() }    // the style, menu and preview choices drawn
        }
        }
        editing?.let { id ->
            val row = list.firstOrNull { it.id == id }
            fun done(save: Boolean) { try { keyboard?.hide() } catch (_: Exception) { }; if (save) { m.setUi(id, if (id == "tmdbkey" || id == "udpproxy") draft.filter { !it.isWhitespace() } else draft.trim()); if (id == "clean" || id == "logosdir") m.reclean() }; editing = null }
            Box(Modifier.fillMaxSize().background(Th.bg.copy(alpha = 0.94f)), contentAlignment = Alignment.TopCenter) {      // near the top: the keyboard fills the lower half
                Column(Modifier.padding(top = fs * 3f).fillMaxWidth(0.9f).widthIn(max = fs * 40f).clip(RoundedCornerShape(fs * Th.cr * 0.6f)).background(Th.surface).padding(fs * 1.2f),
                    verticalArrangement = Arrangement.spacedBy(fs * 0.8f)) {
                    Text(row?.label.orEmpty(), color = Th.text, fontSize = fsp(1.4f), fontWeight = FontWeight.Bold)
                    Box(Modifier.fillMaxWidth().height(fs * 2.8f).clip(RoundedCornerShape(fs * Th.cr * 0.5f)).background(Th.field)
                        .border(3.dp, Th.accent, RoundedCornerShape(fs * Th.cr * 0.5f)).padding(horizontal = fs), contentAlignment = Alignment.CenterStart) {
                        BasicTextField(draft, { draft = it }, singleLine = true,
                            modifier = Modifier.fillMaxWidth().focusRequester(editFr).onPreviewKeyEvent { e ->
                                if (e.type != KeyEventType.KeyDown) false
                                else when (e.key) {
                                    Key.Back, Key.Escape -> { done(false); true }
                                    Key.Enter, Key.NumPadEnter -> { done(true); true }
                                    else -> false
                                }
                            },
                            textStyle = TextStyle(color = Th.text, fontSize = fsp(1.3f)), cursorBrush = SolidColor(Th.accent),
                            keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done), keyboardActions = KeyboardActions(onDone = { done(true) }))
                        if (draft.isEmpty()) Text(textHint(id).first, color = Th.faint, fontSize = fsp(1.2f))
                    }
                    Text(textHint(id).second + "   Enter saves   Back cancels   Leave it empty to clear it", color = Th.muted, fontSize = fsp(0.9f))
                }
            }
        }
    }
}

/** Settings on a phone or tablet: a title bar with a back arrow, then cards of rows. A switch flips on a tap, a choice opens a list from the bottom, a page opens. */
@Composable
private fun TouchSettingsView(list: List<SRow>, title: String, sub: String, onBack: () -> Unit, onPage: (String) -> Unit, onText: (SRow) -> Unit) {
    val fs = LocalFs.current
    var picker by remember { mutableStateOf<SRow?>(null) }
    var confirm by remember { mutableStateOf<SRow?>(null) }
    fun isSwitch(r: SRow) = r.kind == "toggle" || (r.kind == "choice" && r.options.size == 2 && r.options.map { it.second.lowercase() }.toSet() == setOf("on", "off"))
    fun switchOn(r: SRow) = if (r.kind == "toggle") r.value.lowercase() in setOf("on", "shown") else r.options.firstOrNull { it.second.equals("on", true) }?.first == r.optValue
    fun tap(r: SRow) {
        when {
            r.kind == "page" -> onPage(r.to)
            r.kind == "toggle" -> r.step(1)
            r.kind == "choice" && isSwitch(r) && r.pick != null -> r.pick.invoke(r.options.first { it.first != r.optValue }.first)
            r.kind == "choice" && r.options.isNotEmpty() && r.pick != null -> picker = r
            r.kind == "choice" || r.kind == "rangeact" -> r.step(1)
            r.kind == "text" -> onText(r)
            r.kind == "action" -> if (r.confirm) confirm = r else r.act()
        }
    }
    Box(Modifier.fillMaxSize().background(Th.bg)) {
        Column(Modifier.fillMaxSize()) {
            Row(Modifier.fillMaxWidth().height(fs * 4.2f).clickable { onBack() }.padding(horizontal = fs), verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(fs * 2.6f).clip(RoundedCornerShape(50)).background(Th.surface), contentAlignment = Alignment.Center) {
                    Text("\u2039", color = Th.text, fontSize = fsp(1.9f), fontWeight = FontWeight.Bold)
                }
                Spacer(Modifier.width(fs * 0.9f))
                Column {
                    Text(title, color = Th.text, fontSize = fsp(1.5f), fontWeight = FontWeight.Bold, maxLines = 1)
                    if (sub.isNotEmpty()) Text(sub, color = Th.muted, fontSize = fsp(0.8f), maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
            }
            LazyColumn(Modifier.fillMaxSize(), contentPadding = PaddingValues(horizontal = fs, vertical = fs * 0.2f)) {
                itemsIndexed(list) { i, r ->
                    if (r.kind == "head") {
                        Text(r.label.uppercase(), color = Th.accent, fontSize = fsp(0.85f), fontWeight = FontWeight.Bold, modifier = Modifier.padding(start = fs * 0.6f, top = fs * 1.3f, bottom = fs * 0.4f))
                        return@itemsIndexed
                    }
                    // the first page is sorted into groups, as phone settings usually are
                    val groupStarts = setOf("appearance", "playback", "playlists", "system")
                    val onRoot = title == "Settings"
                    fun startsGroup(x: SRow?) = onRoot && x?.kind == "page" && x.to in groupStarts
                    val group = if (startsGroup(r)) when (r.to) { "appearance" -> "Look and feel"; "playback" -> "Watching"; "playlists" -> "Your library"; else -> "App" } else null
                    if (group != null) Text(group.uppercase(), color = Th.muted, fontSize = fsp(0.8f), fontWeight = FontWeight.Bold, modifier = Modifier.padding(start = fs * 0.6f, top = fs * (if (i == 0) 0.6f else 1.3f), bottom = fs * 0.4f))
                    if (onRoot && r.kind == "action") Spacer(Modifier.height(fs * 1.3f))   // Reset stands apart from the cards above
                    val first = list.getOrNull(i - 1)?.kind.let { it == null || it == "head" } || startsGroup(r) || (onRoot && r.kind == "action")
                    val last = list.getOrNull(i + 1)?.kind.let { it == null || it == "head" } || startsGroup(list.getOrNull(i + 1)) || (onRoot && list.getOrNull(i + 1)?.kind == "action")
                    val rad = fs * Th.cr * 0.7f
                    val shape = RoundedCornerShape(topStart = if (first) rad else 0.dp, topEnd = if (first) rad else 0.dp, bottomStart = if (last) rad else 0.dp, bottomEnd = if (last) rad else 0.dp)
                    val sw = isSwitch(r)
                    Column(Modifier.fillMaxWidth().clip(shape).background(Th.surface).background(Th.accent.copy(alpha = 0.06f))) {
                        Row(Modifier.fillMaxWidth().heightIn(min = fs * 4.4f).clickable(enabled = r.kind != "info") { tap(r) }.padding(horizontal = fs * 1.1f, vertical = fs * 0.7f), verticalAlignment = Alignment.CenterVertically) {
                            if (r.kind == "page" && r.to in setOf("appearance", "playback", "picture", "live", "movies", "playlists", "privacy", "system")) {
                                Box(Modifier.size(fs * 2.7f).clip(RoundedCornerShape(fs * 0.8f)).background(Th.accent.copy(alpha = 0.18f)), contentAlignment = Alignment.Center) {
                                    NavIcon(if (r.to == "live") "tv" else r.to, Th.accent, fs * 1.5f)
                                }
                                Spacer(Modifier.width(fs * 1.1f))
                            }
                            Column(Modifier.weight(1f)) {
                                Text(r.label, color = Th.text, fontWeight = if (r.kind == "page") FontWeight.SemiBold else FontWeight.Normal, fontSize = fsp(1.1f), maxLines = 2, overflow = TextOverflow.Ellipsis)
                                when {
                                    r.kind == "choice" && !sw && r.value.isNotEmpty() -> Text(r.value, color = Th.accent, fontSize = fsp(0.95f), fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    r.kind == "info" && r.value.isNotEmpty() -> Text(r.value, color = Th.muted, fontSize = fsp(0.9f), maxLines = 2, overflow = TextOverflow.Ellipsis)
                                    r.help.isNotEmpty() -> Text(r.help, color = Th.muted, fontSize = fsp(0.85f), maxLines = 2, overflow = TextOverflow.Ellipsis)
                                }
                            }
                            if (sw) {
                                val on = switchOn(r)
                                Box(Modifier.padding(start = fs).width(fs * 3.2f).height(fs * 1.8f).clip(RoundedCornerShape(50)).background(if (on) Th.accent else Th.field)) {
                                    Box(Modifier.align(if (on) Alignment.CenterEnd else Alignment.CenterStart).padding(fs * 0.2f).size(fs * 1.4f).clip(RoundedCornerShape(50)).background(if (on) Th.bg else Th.muted))
                                }
                            } else if (r.kind == "page") {
                                if (r.value.isNotEmpty()) Text(r.value, color = Th.muted, fontSize = fsp(0.85f), modifier = Modifier.padding(start = fs))
                                Text("\u203A", color = Th.accent, fontSize = fsp(1.8f), modifier = Modifier.padding(start = fs * 0.6f))
                            } else if (r.kind == "action" && r.value.isNotEmpty()) {
                                Text(r.value, color = Th.muted, fontSize = fsp(0.85f), maxLines = 1, modifier = Modifier.padding(start = fs))
                            }
                        }
                        if (!last) Box(Modifier.padding(start = fs * 1.1f).fillMaxWidth().height(1.dp).background(Th.accent.copy(alpha = 0.18f)))
                    }
                }
                item { Spacer(Modifier.height(fs * 2f)) }
            }
        }
        picker?.let { r ->
            PickSheet(r.label, r.options.map { it.second }, r.options.indexOfFirst { it.first == r.optValue }, { i -> r.pick?.invoke(r.options[i].first); picker = null }) { picker = null }
        }
        confirm?.let { r ->
            BackHandler { confirm = null }
            Box(Modifier.fillMaxSize().background(Color(0x99000000)).clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { confirm = null })
            Column(Modifier.align(Alignment.BottomCenter).fillMaxWidth().clip(RoundedCornerShape(topStart = fs * 1.4f, topEnd = fs * 1.4f)).background(Th.popup)
                .clickable(indication = null, interactionSource = remember { androidx.compose.foundation.interaction.MutableInteractionSource() }) { }.padding(fs * 1.4f)) {
                Text(r.label, color = Th.text, fontSize = fsp(1.3f), fontWeight = FontWeight.Bold)
                Text(if (r.help.isNotEmpty()) r.help else "Are you sure?", color = Th.muted, fontSize = fsp(0.95f), modifier = Modifier.padding(top = fs * 0.5f))
                Row(Modifier.padding(top = fs * 1.2f), horizontalArrangement = Arrangement.spacedBy(fs * 0.8f)) {
                    TButton("Confirm", true) { r.act(); confirm = null }
                    TButton("Cancel", false) { confirm = null }
                }
            }
        }
    }
}

/** A small drawing of the TV screen that follows the Layout settings (same numbers the real screen uses). */
@Composable
private fun LayoutPicture() {
    val fs = LocalFs.current
    val style = Th.styleId
    val noPreview = style == "guide"
    val list = style == "list"
    val right = Th.sideId == "right" && style == "custom"
    val shape = RoundedCornerShape(fs * Th.cr * 0.4f)
    BoxWithConstraints(Modifier.fillMaxWidth().aspectRatio(16f / 9f).clip(shape).background(Th.field).border(1.dp, Th.line, shape)) {
        val w = maxWidth; val h = maxHeight
        val mg = w * 0.03f
        val pw = if (noPreview) 0.dp else w * Th.previewFrac
        val ph = pw * 9f / 16f
        val guideTop = mg + (if (noPreview) 0.dp else ph) + mg * 1.4f
        val rowh = h * 0.069f * Th.menuScale
        if (!noPreview) {
            Box(Modifier.offset(if (right) w - pw - mg else mg, mg).size(pw, ph).clip(RoundedCornerShape(3.dp)).background(Color.Black).border(1.dp, Th.line, RoundedCornerShape(3.dp)), contentAlignment = Alignment.Center) {
                Text("▶", color = Th.muted, fontSize = fsp(0.9f))
            }
            val avail = w - pw - mg * 3
            if (avail > w * 0.1f) Column(Modifier.offset(if (right) mg else mg * 2 + pw, mg), verticalArrangement = Arrangement.spacedBy(h * 0.02f)) {
                Box(Modifier.width(avail * 0.8f).height(h * 0.035f).clip(RoundedCornerShape(2.dp)).background(Th.text))
                Box(Modifier.width(avail * 0.5f).height(h * 0.02f).clip(RoundedCornerShape(2.dp)).background(Th.muted))
                Box(Modifier.width(avail * 0.9f).height(h * 0.02f).clip(RoundedCornerShape(2.dp)).background(Th.faint))
            }
        }
        val rowH2 = if (list) rowh * 1.45f else rowh
        val n = ((h - guideTop - mg) / (rowH2 + 1.dp)).toInt().coerceAtLeast(0)
        Column(Modifier.offset(mg, guideTop).width(w - mg * 2), verticalArrangement = Arrangement.spacedBy(1.dp)) {
            repeat(n) { i ->
                Box(Modifier.fillMaxWidth().height(rowH2).background(if (i == 0) Th.cellLo else Color.Transparent)) {
                    val rw = w - mg * 2
                    val chan = rw * (if (list) 0.3f else 0.27f)
                    // channel part: number, logo, name (the same in both styles)
                    Box(Modifier.offset(rw * 0.015f, rowH2 * 0.4f).width(rw * 0.03f).height(rowH2 * 0.2f).clip(RoundedCornerShape(1.dp)).background(if (i == 0) Th.accent else Th.faint))
                    Box(Modifier.offset(rw * 0.055f, rowH2 * 0.14f).width(rw * 0.07f).height(rowH2 * 0.72f).clip(RoundedCornerShape(2.dp)).background(Th.line))
                    Box(Modifier.offset(rw * 0.135f, rowH2 * 0.36f).width(chan - rw * 0.17f).height(rowH2 * 0.28f).clip(RoundedCornerShape(2.dp)).background(if (i == 0) Th.accent else Th.text))
                    if (list) {
                        // now and next: the programme, its progress and what follows
                        Box(Modifier.offset(chan + rw * 0.01f, rowH2 * 0.12f).width(rw * 0.42f).height(rowH2 * 0.26f).clip(RoundedCornerShape(2.dp)).background(if (i == 0) Th.accent else Th.text))
                        Box(Modifier.offset(chan + rw * 0.01f, rowH2 * 0.46f).width(rw * 0.22f).height(rowH2 * 0.08f).clip(RoundedCornerShape(2.dp)).background(Th.line))
                        Box(Modifier.offset(chan + rw * 0.01f, rowH2 * 0.62f).width(rw * 0.3f).height(rowH2 * 0.16f).clip(RoundedCornerShape(2.dp)).background(Th.faint))
                    } else {
                        // the timeline: programme blocks, the first one selected on the first row
                        val spans = listOf(0.0f to 0.3f, 0.3f to 0.62f, 0.62f to 1f)
                        val tl = rw - chan
                        spans.forEachIndexed { k, (x0, x1) ->
                            Box(Modifier.offset(chan + tl * x0, 2.dp).width(tl * (x1 - x0) - 2.dp).height(rowH2 - 4.dp).clip(RoundedCornerShape(2.dp))
                                .background(if (i == 0 && k == 0) Th.accent else Th.cellHi))
                        }
                    }
                }
            }
        }
    }
}

/** The rows the layout picture belongs to: it shows only while one of them is chosen. */
private val LAYOUT_ROWS = setOf("layoutstyle", "menu", "previewsize", "previewside")
private val VOD_ROWS = setOf("vodview", "poster", "listrows", "listtext", "listwidth")

/** A small drawing of Movies and Shows as the settings have it: the poster grid, or the list with its details. */
@Composable
private fun VodPicture(m: AppModel) {
    val fs = LocalFs.current
    val list = m.ui("vodview", "posters") == "list"
    val shape = RoundedCornerShape(fs * Th.cr * 0.4f)
    BoxWithConstraints(Modifier.fillMaxWidth().aspectRatio(16f / 9f).clip(shape).background(Th.field).border(1.dp, Th.line, shape)) {
        val w = maxWidth; val h = maxHeight
        val mg = w * 0.03f
        if (!list) {
            val cols = when (Th.posterId) { "xsmall" -> 8; "small" -> 6; "large" -> 4; "huge" -> 3; else -> 5 }
            val infoH = h * 0.2f
            Box(Modifier.offset(mg, mg).size(w - mg * 2, infoH).clip(RoundedCornerShape(3.dp)).background(Th.cell)) {
                Box(Modifier.offset(infoH * 0.1f, infoH * 0.1f).size(infoH * 0.5f, infoH * 0.8f).clip(RoundedCornerShape(2.dp)).background(Th.line))
                Box(Modifier.offset(infoH * 0.75f, infoH * 0.2f).size((w - mg * 2) * 0.3f, infoH * 0.15f).clip(RoundedCornerShape(2.dp)).background(Th.text))
                Box(Modifier.offset(infoH * 0.75f, infoH * 0.5f).size((w - mg * 2) * 0.5f, infoH * 0.1f).clip(RoundedCornerShape(2.dp)).background(Th.muted))
            }
            val gap = mg * 0.5f
            val cw = (w - mg * 2 - gap * (cols - 1).toFloat()) / cols.toFloat()
            val ch = cw * 1.5f
            val top = mg * 1.5f + infoH
            val rows = ((h - top - mg) / (ch + gap)).toInt().coerceAtLeast(1)
            Column(Modifier.offset(mg, top), verticalArrangement = Arrangement.spacedBy(gap)) {
                repeat(rows) { r -> Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                    repeat(cols) { c -> Box(Modifier.size(cw, ch).clip(RoundedCornerShape(2.dp)).background(if (r == 0 && c == 0) Th.accent else Th.line)) }
                } }
            }
        } else {
            val lf = Th.listFrac
            val rowFrac = when (Th.listRowId) { "xsmall" -> 0.09f; "small" -> 0.125f; "large" -> 0.21f; "huge" -> 0.27f; else -> 0.165f }
            val tk = when (Th.listTextId) { "small" -> 0.6f; "large" -> 1.4f; "huge" -> 1.8f; else -> 1f }
            val rh = h * rowFrac
            val n = ((h - mg * 2) / (rh + 2.dp)).toInt().coerceAtLeast(1)
            Column(Modifier.offset(mg, mg).width((w - mg * 2) * lf), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                repeat(n) { i ->
                    Box(Modifier.fillMaxWidth().height(rh).clip(RoundedCornerShape(2.dp)).background(if (i == 0) Th.cellHi else Th.cell)) {
                        Box(Modifier.offset(2.dp, 2.dp).size(rh * 0.7f, rh - 4.dp).clip(RoundedCornerShape(2.dp)).background(Th.line))
                        val bh = minOf(rh * 0.5f, rh * 0.2f * tk)
                        Box(Modifier.offset(rh * 0.85f, rh * 0.5f - bh / 2f).size((w - mg * 2) * lf * 0.4f, bh).clip(RoundedCornerShape(2.dp)).background(if (i == 0) Th.accent else Th.muted))
                    }
                }
            }
            if (lf < 1f) Box(Modifier.offset(mg + (w - mg * 2) * lf + mg, mg).size(w - (mg + (w - mg * 2) * lf + mg) - mg, h - mg * 2).clip(RoundedCornerShape(3.dp)).background(Th.cell)) {
                val iw = (w - (mg + (w - mg * 2) * lf + mg) - mg)
                Box(Modifier.offset(iw * 0.1f, iw * 0.1f).size(iw * 0.8f, iw * 0.48f).clip(RoundedCornerShape(2.dp)).background(Th.line))
            }
        }
    }
}

/** What the typing box shows for each text setting: an example in the empty box and the help line under it. */
private fun textHint(id: String): Pair<String, String> = when (id) {
    "clean" -> "NF -, UK:, |US|, HD" to "Separate entries with commas   Suggestions: NF -, UK:, |US|, HD, FHD   Begin with re: for a pattern"
    "vodprefixes" -> "AMZ, NF, EN -" to "Separate entries with commas   Suggestions: NF -, AMZ, EN -, DSNP   Begin with re: for a pattern"
    "tmdbkey" -> "your TMDB v3 key" to "Paste the key from themoviedb.org > Settings > API"
    "logosdir" -> "/sdcard/logos" to "A folder of pictures named like the channels (subfolders are read too)"
    "epgextra" -> "http://example.com/guide.xml" to "Separate links with a space"
    "udpproxy" -> "192.168.1.2:4022" to "The address and port of a udpxy proxy on your network"
    else -> "" to ""
}

/** "12.3 GB free of 64.0 GB" for the storage [dir] is on. */
private fun freeSpace(dir: java.io.File): String = try {
    dir.mkdirs()
    val st = android.os.StatFs(dir.path)
    "%.1f GB free of %.1f GB".format(st.availableBytes / 1e9, st.totalBytes / 1e9)
} catch (_: Exception) { "Not known" }
