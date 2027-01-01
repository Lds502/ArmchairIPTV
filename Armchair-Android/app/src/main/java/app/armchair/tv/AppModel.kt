package app.armchair.tv

import org.json.JSONObject
import androidx.compose.ui.graphics.toArgb
import android.app.Application
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.job
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

class AppModel(app: Application) : AndroidViewModel(app) {
    companion object {
        const val G_FAV = "*fav"
        const val G_RECENT = "*recent"
        const val G_CODE = "*code:"
        const val G_SEARCH = "*search"
        const val G_LIST = "*fav:"
    }

    private val store = Store(app).also { it.setPref("private", ""); it.pref("recprev", "").takeIf { p -> p.isNotEmpty() }?.let { p -> it.setPref("recommend", p); it.setPref("recprev", "") }; it.pref("searchprev", "").takeIf { p -> p.isNotEmpty() }?.let { p -> it.setPref("savesearch", p); it.setPref("searchprev", "") }; Th.lowEnd = deviceLowEnd(app); Th.tvDevice = deviceIsTv(app); Th.load(it); Http.userAgent = UA_STRINGS[it.pref("ua", "default")]?.ifEmpty { null } ?: "ArmchairTV/0.1" }
    var uiRev by mutableIntStateOf(0)
    fun setUi(k: String, v: String) {
        if (k == "imdb" && v == "on" && !tmdbOn()) {
            toast("Switch on TMDB and enter its key first (Extra details). IMDb ratings need it for titles the IMDb list cannot place")
            return
        }
        if (k == "private") {
            // recommendations are switched off for the length of private viewing, and back to what they were after it
            // and so is remembering searches (the setting reads Off while it lasts, and goes back to what it was)
            if (v == "on" && store.pref("private", "off") != "on") {
                store.setPref("recprev", store.pref("recommend", "on")); store.setPref("recommend", "off")
                store.setPref("searchprev", store.pref("savesearch", "on")); store.setPref("savesearch", "off")
            } else if (v != "on") {
                store.pref("recprev", "").takeIf { it.isNotEmpty() }?.let { store.setPref("recommend", it); store.setPref("recprev", "") }
                store.pref("searchprev", "").takeIf { it.isNotEmpty() }?.let { store.setPref("savesearch", it); store.setPref("searchprev", "") }
            }
        }
        if (k.startsWith("tmdb") && k != "tmdbtest") tmdbChanged()
        if (k == "imdb") { detailCache.clear(); imdbReset(); if (v == "on" && (!Imdb.have(imdbFile()) || !Imdb.haveTitles(imdbTitlesFile()) || System.currentTimeMillis() - imdbFile().lastModified() > Imdb.STALE_MS)) imdbMaybeUpdate(true) }
        store.setPref(k, v); Th.load(store); uiRev++; if (k == "ua" || k.isEmpty()) applyUa(); if (k == "private" || k == "recommend" || k == "privfav" || k == "privcont" || k.isEmpty()) refreshRecCats(); if (k == "vodgroups") reorderVodCats() }
    fun applyUa() { Http.userAgent = UA_STRINGS[store.pref("ua", "default")]?.ifEmpty { null } ?: "ArmchairTV/0.1" }
    fun ui(k: String, d: String): String { uiRev; return store.pref(k, d) }
    /** The custom theme starts as the theme in use (once), so switching to it changes nothing until a colour is changed. */
    fun adoptCustom() {
        if (store.pref("cset", "") == "1") return
        val t = "@" + Th.themeId
        store.setPref("cbg", t); store.setPref("ctext", t); store.setPref("csurface", t); store.setPref("caccent", t)
        store.setPref("cset", "1")
        Th.load(store); uiRev++
    }
    /** Back to a fresh custom theme: off, and the next time it is used it starts from the theme then in use. */
    fun resetCustom() { for (k in listOf("cbg", "ctext", "csurface", "caccent", "cset", "usecustom")) store.setPref(k, ""); Th.load(store); uiRev++ }
    /** A movie or show name as shown: without your own entries from Settings. */
    private var prefixesFor = "\u0000"
    private var prefixes: List<String> = emptyList()
    fun vodName(n: String): String {
        val raw = ui("vodprefixes", "")
        if (raw != prefixesFor) { prefixes = parsePrefixes(raw); prefixesFor = raw }
        return if (prefixes.isEmpty()) n else cleanWith(n, prefixes)
    }
    fun uiInt(k: String, d: Int) = ui(k, d.toString()).toIntOrNull() ?: d
    /** Steps a stored choice through [opts] (value to label) by [dir]. */
    fun cycleUi(k: String, d: String, opts: List<Pair<String, String>>, dir: Int) {
        val i = opts.indexOfFirst { it.first == ui(k, d) }.coerceAtLeast(0)
        setUi(k, opts[(i + dir + opts.size) % opts.size].first)
    }
    fun uiLabel(k: String, d: String, opts: List<Pair<String, String>>) = opts.firstOrNull { it.first == ui(k, d) }?.second ?: d

    var channels by mutableStateOf<List<Channel>>(emptyList())
    var loading by mutableStateOf(false)
    var error by mutableStateOf<String?>(null)
    var loggedIn by mutableStateOf(false)
    var playing by mutableStateOf<Channel?>(null)
    /** A live player handed over from full screen to the preview tile (channel id, player). */
    /** The preview tile plays only after a channel has been watched and left with Back; Stop turns it off again. */
    var previewActive by mutableStateOf(false)
    /** Back from the full-screen player: it stays up under the guide while the guide fades in over it, then [finishExit] lets it go. */
    var exiting by mutableStateOf(false)
    /** Where the guide's preview tile is on screen (null when it is not showing): the full-screen picture grows from it and shrinks back to it. */
    var tileRect: androidx.compose.ui.geometry.Rect? = null
    var exitAct: (() -> Unit)? = null
    var exitGrow = true      // the picture shrinks into the guide's tile (live), rather than the guide simply fading in (films)
    /** The tile's channel logo stays hidden from the moment the picture leaves it until the preview shows its first frame, so the logo does not flash in between. */
    var holdLogo by mutableStateOf(false)
    /** The last full-screen frame, held in the tile from the end of the shrink until the preview has its own first frame (no black gap between the two). */
    var tileSnap by mutableStateOf<androidx.compose.ui.graphics.ImageBitmap?>(null)
    /** The guide is no longer drawn: the picture has finished growing. Until then the tile's own preview stays up under it (it keeps its last frame). */
    var inFull by mutableStateOf(false)
    /** The player has been given to the preview tile, which is getting its first live pictures while the full-screen picture still covers it. */
    var docking by mutableStateOf(false)
    /** The full-screen picture has finished growing out of the tile (so the guide under it can go). */
    var grown by mutableStateOf(false)
    fun finishExit() {
        if (!exiting) return
        val a = exitAct; exitAct = null; a?.invoke()
        docking = false
        exiting = false
    }
    /** The channel left with Back, still playing in the preview: highlighting other channels does not change it. */
    var previewCh by mutableStateOf<Channel?>(null)
    var handoff: Pair<String, androidx.media3.exoplayer.ExoPlayer>? = null
    /** The handed-over player is showing a catch-up programme, not the live channel (so full screen must not adopt it as live). */
    var handoffCatchup = false
    /** The provider's clock against UTC, in seconds (from its server_info); catch-up addresses are stamped in it. */
    @Volatile var serverOffsetSec: Long? = null
    /** A box with little memory or an old system (a Fire Stick, say): the extras that cost it speed start switched off. */
    val lowEnd: Boolean get() = deviceLowEnd(getApplication())
    /** When a key was last pressed (uptime). */
    @Volatile var lastKeyAt = 0L
    /** A small box: waits until the remote has been left alone for [ms], so background work does not compete with scrolling (gives up after about a minute). */
    suspend fun quiet(ms: Long = 2000L) {
        if (!lowEnd) return
        var n = 0
        while (android.os.SystemClock.uptimeMillis() - lastKeyAt < ms && n++ < 150) delay(400)
    }
    /** Live preview starts on, except on a low-end box, where a second video decoding behind the list makes it stutter. */
    /** On everywhere, small boxes too (they get a short buffer and an SD-sized picture for it); Settings > Live TV > Streaming turns it off. */
    val previewDefault: String get() = "on"
    /** Off on a small box: it would write every channel watched to its storage as well. */
    val prerecDefault: String get() = if (lowEnd) "off" else "on"
    var previewCatchup = false
    var handoffOrigin = 0L
    var previewOrigin = 0L
    /** The player running in the preview tile; full screen takes it over so the channel does not restart. */
    var livePreview: Pair<String, androidx.media3.exoplayer.ExoPlayer>? = null
    /** Every player the guide's preview has made and still holds (main thread). Whatever is left when the preview goes away is stopped, so none plays on unseen. */
    val previewPlayers = HashSet<androidx.media3.exoplayer.ExoPlayer>()
    /** The preview was left playing as Settings opened; the guide takes it back (or it is stopped a moment after Settings closes). */
    var previewKept = false
    /** Where each player's downloaded bytes can be copied to a recording (see Tee.kt). */
    val taps = java.util.WeakHashMap<androidx.media3.exoplayer.ExoPlayer, RecTap>()
    val loads = java.util.WeakHashMap<androidx.media3.exoplayer.ExoPlayer, SwitchingLoadControl>()
    /** The full-screen player, while there is one. */
    var playback: Playback? = null
    fun dropKeptPreview() {
        previewKept = false
        val l = previewPlayers.toList(); previewPlayers.clear(); livePreview = null
        for (q in l) try { q.release() } catch (_: Throwable) {}
    }
    // main screen position: level 0 guide, 1 groups, 2 rail
    var level by mutableIntStateOf(1)
    var railIndex by mutableIntStateOf(1)
    var guideFull by mutableStateOf(false)
    var row by mutableIntStateOf(0)
    var cursor by mutableLongStateOf(System.currentTimeMillis())
    var searchOpen by mutableStateOf(false)
    /** Wall time a catch-up should open at when playback starts (0 = live). */
    var playAt = 0L
    /** Set by a player that was carried over from the preview tile and now needs a catch-up stream: the screen opens it on a new player of its own. */
    var reopenAt = 0L

    var epg by mutableStateOf<EpgIndex?>(null)
    var epgStatus by mutableStateOf("")
    /** The start-up screen stays while a guide that is due downloads (loadEpg with splash = true). */
    var guideHold by mutableStateOf(false)
    /** Touch guide: 0 closed, 1 the list of channel groups, 2 one group's timeline. */
    var tGuide by mutableIntStateOf(0)
    var tGuideGroup by mutableStateOf<String?>(null)
    /** The touch main screen's tab, kept here so coming back from a film page or the guide lands where you were. */
    var tTab by mutableStateOf("home")
    /** Wall clock, refreshed every 20 s so now/next and the progress lines move. */
    var now by mutableStateOf(System.currentTimeMillis())

    /** Which list is showing: null = all, a group name, or one of the G_ lists. */
    var group by mutableStateOf<String?>(null)   // every start begins at the top, on All channels
    /** The country / content group opened out in the left list: only by pressing OK on it, or by being inside it. */
    var expandedCode by mutableStateOf<String?>(null)
    var everPlayed = false      // set once anything has been played this run
    var userMoved = false       // set once a key has been pressed in the lists
    var query by mutableStateOf("")
    var favLists by mutableStateOf(store.favLists())
    /** Every channel that is in any favourite list. */
    private var favsSrc: List<*>? = null
    private var favsVal: Set<String> = emptySet()
    /** Every favourite's key. Built once per change of the lists: the rows ask for it on every redraw. */
    val favs: Set<String> get() { val s = favLists; if (favsSrc !== s) { favsVal = s.flatMapTo(HashSet()) { it.keys }; favsSrc = s }; return favsVal }
    var favScreenOpen by mutableStateOf(false)
    var recents by mutableStateOf(store.recents())
    var autoResume by mutableStateOf(store.autoResume)
    val lastKey: String? get() = store.lastChannel
    var guideHours by mutableIntStateOf(store.guideHours)
    var hidden by mutableStateOf(store.hiddenGroups())
    var sortAz by mutableStateOf(store.sortAz)
    var settingsOpen by mutableStateOf(false)
    /** The Settings page showing (kept while the playlists screen is over it, so Back from there returns to it). */
    var settingsPage by mutableStateOf("")
    /** My recordings: a page of its own, like Settings (no side menu). */
    var recOpen by mutableStateOf(false)
    /** Which part of the app the rail shows: tv, movies or shows. */
    var section by mutableStateOf("tv")

    /** The list the playing channel came from, for channel up/down. */
    private var zapList: List<Channel> = emptyList()
    var currentLogin: Login? = null

    // worked out once per channel list, not on every redraw
    private var groupsSrc: List<Channel>? = null
    private var groupsVal: List<String> = emptyList()
    val groups: List<String> get() { val c = channels; if (groupsSrc !== c) { groupsVal = c.map { it.group }.distinct(); groupsSrc = c }; return groupsVal }

    /** How the groups are ordered, from the one Sort setting: the provider's order, A to Z, or the biggest first. */
    fun groupOrder(): String = when (ui("sortby", "playlist")) { "name" -> "az"; "size" -> "size"; else -> "provider" }

    /** Groups the left panel shows: hidden ones left out, in the provider's order or A to Z. */
    fun visibleGroups(): List<String> {
        val hid = hidden
        val l = groups.filter { it !in hid }
        // Settings > Live TV > Channels > Sort; the old S key (sortAz) still flips to A to Z
        return if (groupOrder() != "provider") l.sortedBy { it.lowercase() } else l
    }

    // ---- account and library check (Xtream only)
    var accountText by mutableStateOf("")
    var libraryText by mutableStateOf("")
    fun checkAccount() {
        val l = currentLogin?.takeIf { it.kind == "xtream" } ?: run { accountText = "Only for Xtream providers"; return }
        accountText = "Checking..."
        viewModelScope.launch { accountText = withContext(Dispatchers.IO) { try { Vod.account(l) } catch (e: Throwable) { "The check failed: ${e.message ?: e.javaClass.simpleName}" } } }
    }
    var epgCheckText by mutableStateOf("")
    /** Settings > Guide > Check extra guide links: each link is asked whether it answers with a guide. */
    fun checkGuideLinks() {
        val links = splitGuideUrls(ui("epgextra", ""))
        if (links.isEmpty()) { epgCheckText = "Add links above first"; return }
        epgCheckText = "Checking..."
        viewModelScope.launch {
            val results = withContext(Dispatchers.IO) { links.map { EpgLoader.check(it) } }
            val bad = results.withIndex().filter { !it.value.first }.map { "link ${it.index + 1} ${it.value.second}" }
            epgCheckText = if (bad.isEmpty()) "All ${links.size} answer" else "${links.size - bad.size} of ${links.size} answer; " + bad.joinToString("; ")
        }
    }
    fun checkLibrary() {
        val l = currentLogin?.takeIf { it.kind == "xtream" } ?: run { libraryText = "Only for Xtream providers"; return }
        libraryText = "Checking... (this can take a minute)"; toast("Checking the library. This can take a minute…")
        viewModelScope.launch { libraryText = withContext(Dispatchers.IO) { try { Vod.libraryCheck(l) { libraryText = it } } catch (e: Throwable) { "The check failed: ${e.message ?: e.javaClass.simpleName}" } } }
    }

    // ---- recording
    class ActiveRec(val name: String, val started: Long = System.currentTimeMillis()) {
        lateinit var job: Job
        /** The player whose stream is copied; null when the recording has a connection of its own. */
        var player: androidx.media3.exoplayer.ExoPlayer? = null
        /** Null for a moment, while the folder is looked up. */
        @Volatile var file: java.io.File? = null
    }
    val recording = mutableStateMapOf<String, ActiveRec>()
    var recFiles by mutableStateOf<List<java.io.File>>(emptyList())
    var recIdx by mutableIntStateOf(0)
    var recBytes by mutableLongStateOf(0L)
    /** The folder browser for recordings is open; what it last said. */
    var folderPick by mutableStateOf(false)
    var pickNote by mutableStateOf("")
    /** Set by the activity: asks the system for access to the device's folders. */
    var askStorage: (() -> Unit)? = null
    fun storageOk(): Boolean {
        val ctx = getApplication<android.app.Application>()
        return if (android.os.Build.VERSION.SDK_INT >= 30) android.os.Environment.isExternalStorageManager()
        else androidx.core.content.ContextCompat.checkSelfPermission(ctx, android.Manifest.permission.WRITE_EXTERNAL_STORAGE) == android.content.pm.PackageManager.PERMISSION_GRANTED
    }
    /** Settings > Recording > Choose a folder: the browser if the app may see the device's folders, otherwise the system's question first. */
    fun openFolderPick() {
        if (storageOk()) { pickNote = ""; folderPick = true }
        else { pickNote = "Allow access to files, then choose again"; askStorage?.invoke() }
    }
    var recDelete by mutableStateOf("")
    var recNote by mutableStateOf("")
    /** Places a recording can go: the app's folder on each storage the box has (internal, SD card, USB), no permission needed. */
    fun recVolumes(): List<Pair<String, String>> {
        val ctx = getApplication<android.app.Application>()
        val dirs = ctx.getExternalFilesDirs(null).filterNotNull()
        return dirs.mapIndexed { i, d ->
            val free = try { d.usableSpace / 1073741824.0 } catch (_: Exception) { 0.0 }
            i.toString() to ((if (i == 0) "Internal storage" else "Removable storage " + i) + "  (%.1f GB free)".format(free))
        }.ifEmpty { listOf("0" to "Internal storage") }
    }
    fun recDirs(): List<java.io.File> {
        val ctx = getApplication<android.app.Application>()
        return ctx.getExternalFilesDirs(null).filterNotNull().map { java.io.File(it, "Recordings") }.ifEmpty { listOf(java.io.File(ctx.filesDir, "Recordings")) }
    }
    /** Reads the recordings folders off the main thread (a big or slow chosen folder must not hold the screen up). */
    fun refreshRecs() {
        viewModelScope.launch {
            val l = withContext(Dispatchers.IO) { try { Recorder.list(this@AppModel) } catch (e: Exception) { android.util.Log.w("Rec", "list: ${e.message}"); emptyList() } }
            recFiles = l; recIdx = recIdx.coerceIn(0, (recFiles.size - 1).coerceAtLeast(0))
        }
    }
    fun recordedFrom(p: androidx.media3.exoplayer.ExoPlayer) = recording.values.any { it.player === p }
    /** The app is not on the screen. */
    var away = false
        private set
    /** How often the app has come back to the screen. */
    var backs by mutableIntStateOf(0)
        private set
    fun appLeft() {
        away = true
        playback?.appLeft()
        for (p in previewPlayers + listOfNotNull(handoff?.second)) if (leaving(false, recordedFrom(p), false) == Leaving.MUTE) p.volume = 0f else p.stop()
    }
    fun appBack() {
        if (!away) return
        away = false; backs++
        playback?.appBack()
        if (playing == null) livePreview?.second?.volume = 1f
    }
    private fun keepRecording() = RecordService.show(getApplication(), recording.values.map { it.name })
    private var lastStopId = ""; private var lastStopMs = 0L
    fun toggleRecord(c: Channel) {
        recording[c.id]?.let {
            // Stop: the recording leaves the list at once (what is still waiting is written to the file in the background).
            Dbg.i("armchair") { "Rec: stop pressed for '${c.name}' after ${(System.currentTimeMillis() - it.started) / 1000}s" }
            lastStopId = c.id; lastStopMs = System.currentTimeMillis()
            recording.remove(c.id); keepRecording()
            it.job.cancel(); return
        }
        // a second press of the same button right after a stop (a key that fires twice) is not a request to start again
        if (lastStopId == c.id && System.currentTimeMillis() - lastStopMs < 1500) { Dbg.i("armchair") { "Rec: press right after a stop ignored" }; return }
        Dbg.i("armchair") { "Rec: start for '${c.name}'" }
        val stamp = java.text.SimpleDateFormat("yyyyMMdd_HHmm", java.util.Locale.US).format(java.util.Date())
        val name = c.name.replace(Regex("[^A-Za-z0-9]+"), "_").trim('_') + "__" + stamp
        val limit = ui("reclimit", "off").toIntOrNull() ?: 0
        // The channel on screen is recorded from the stream the player is already reading (one connection, and the recording is where the viewer is).
        // Any other channel has a connection of its own.
        val onScreen = playback?.takeIf { playing?.id == c.id }
        val pbk = onScreen?.takeIf { it.canTee() }
        val shift = onScreen?.shift()      // rewind is on: the player plays from the copy the app keeps, and the recording reads that
        val rec = ActiveRec(c.name)
        rec.player = if (pbk != null || shift != null) onScreen?.player else null
        if (pbk != null) pbk.player.setAudioAttributes(PLAYER_AUDIO, false)      // another app's sound would pause the player, and the recording with it
        rec.job = viewModelScope.launch {
            try {
                val f = withContext(Dispatchers.IO) { Recorder.newFile(Recorder.dir(this@AppModel), name) }
                rec.file = f
                if (pbk != null) Recorder.tee(pbk, f, limit) { recBytes = it } else if (shift != null) Recorder.fromShift(onScreen!!, shift, f, limit) { recBytes = it } else Recorder.run(this@AppModel, c, f, limit) { recBytes = it }
            }
            catch (e: kotlinx.coroutines.CancellationException) { }
            catch (e: Exception) { android.util.Log.w("Rec", "failed: ${e.message}"); val t = "Recording stopped: ${e.message}"; if (playing != null) recNote = t else toast(t) }
            finally {
                withContext(kotlinx.coroutines.NonCancellable + Dispatchers.IO) { rec.file?.let { if (it.exists() && it.length() < 1024) it.delete() } }
                Dbg.i("armchair") { "Rec: '${c.name}' finished after ${(System.currentTimeMillis() - rec.started) / 1000}s, ${rec.file?.length() ?: 0} bytes" }
                if (recording[c.id] === rec) recording.remove(c.id)      // (not a newer recording of the same channel)
                keepRecording(); refreshRecs()
                if (pbk != null) pbk.player.setAudioAttributes(PLAYER_AUDIO, true)
                if (away) appLeft()
            }
        }
        recording[c.id] = rec; recNote = ""
        keepRecording()
        viewModelScope.launch { kotlinx.coroutines.delay(1500); refreshRecs() }
    }
    fun deleteRec(f: java.io.File) { if (recording.values.any { it.file == f }) return; f.delete(); refreshRecs() }
    var recMenu by mutableStateOf<List<Pair<String, String>>?>(null)
    var recMenuIdx by mutableIntStateOf(0)
    fun recOptions(f: java.io.File): List<Pair<String, String>> {
        val out = arrayListOf("play" to "Play", "start" to "Play from the start", "delete" to "Delete this recording")
        val now = System.currentTimeMillis()
        for ((days, label) in listOf(7 to "a week", 30 to "a month")) {
            val n = recFiles.count { now - it.lastModified() > days * 86_400_000L && recording.values.none { r -> r.file == it } }
            if (n > 0) out += "older$days" to "Delete $n older than $label"
        }
        if (recFiles.size > 1) out += "all" to "Delete all ${recFiles.size} recordings"
        return out
    }
    fun recAction(id: String, f: java.io.File) {
        val now = System.currentTimeMillis()
        fun gone(g: java.io.File) { store.clearVodProgress("rec:" + g.name); deleteRec(g) }
        when (id) {
            "play" -> playRec(f)
            "start" -> { store.clearVodProgress("rec:" + f.name); playRec(f) }
            "delete" -> gone(f)
            "older7", "older30" -> { val d = id.removePrefix("older").toLong(); recFiles.filter { now - it.lastModified() > d * 86_400_000L }.forEach { gone(it) } }
            "all" -> recFiles.toList().forEach { gone(it) }
        }
        recMenu = null; refreshRecs()
    }
    fun playRec(f: java.io.File) {
        playingItem = null; playingEpId = null
        val c = Channel(id = "rec:" + f.name, name = Recorder.title(f), group = "Recordings", logo = null, url = f.toURI().toString(), epgId = null, vod = true)
        zapList = emptyList(); playing = c
    }

    // ---- country / content grouping of the channel groups
    fun pinned(): Set<String> = ui("pins", "").split(',').filter { it.isNotEmpty() }.toSet()
    fun togglePin(code: String) { val p = pinned(); setUi("pins", (if (code in p) p - code else p + code).joinToString(",")) }
    fun clearPins() = setUi("pins", "")

    /** The code of the group open in the list: a header, or a group that belongs to one. */
    fun openCode(g: String?): String? {
        val by = ui("groupby", "off")
        if (by == "off" || g == null) return null
        if (g.startsWith(G_CODE)) return g.removePrefix(G_CODE)
        if (g.startsWith("*")) return null
        return Groups.codeOf(g, by).ifEmpty { null }
    }

    /** What the left list shows under the favourites: provider groups, or country / content headers with the open one's groups under it. */
    fun groupEntries(): List<String> {
        val vis = visibleGroups()
        val by = ui("groupby", "off")
        if (by == "off") return vis
        val buckets = LinkedHashMap<String, MutableList<String>>()
        val loose = ArrayList<String>()
        for (g in vis) { val c = Groups.codeOf(g, by); if (c.isEmpty()) loose += g else buckets.getOrPut(c) { ArrayList() } += g }
        if (buckets.isEmpty()) return vis
        val pins = pinned(); val bySize = groupOrder() == "size"; val prov = groupOrder() == "provider"
        val general = Groups.contentCode(Groups.FALLBACK)
        val heads = buckets.keys.sortedWith(compareBy<String>({ it !in pins }, { by == "content" && it == general },
            { if (bySize) -buckets.getValue(it).size else 0 }, { if (prov) "" else Groups.label(it).lowercase() }))
        val open = expandedCode ?: openCode(group).takeIf { group?.startsWith(G_CODE) != true }
        val out = ArrayList<String>()
        for (h in heads) {
            out += G_CODE + h
            if (h == open) out += if (prov) buckets.getValue(h) else buckets.getValue(h).sortedBy { Groups.tailOf(it, by).lowercase() }
        }
        out += if (prov) loose else loose.sortedBy { it.lowercase() }
        return out
    }
    private var gcKey: Triple<Any?, Any?, String>? = null
    private var gcVal: Map<String, Int> = emptyMap()
    fun groupCount(code: String): Int {
        val by = ui("groupby", "off")
        val key = Triple<Any?, Any?, String>(groupsSrc ?: channels, hidden, by)
        if (gcKey?.first !== key.first || gcKey?.second != key.second || gcKey?.third != by) {
            gcVal = visibleGroups().groupingBy { Groups.codeOf(it, by) }.eachCount(); gcKey = key
        }
        return gcVal[code] ?: 0
    }

    init {
        Vod.cacheDir = java.io.File(getApplication<Application>().filesDir, "vodlists")      // the films and shows lists kept on disk
        val left = TimeShift.leftovers(getApplication<Application>().cacheDir)      // listed before anything new is kept there
        viewModelScope.launch(Dispatchers.IO) { left.forEach { it.deleteRecursively() } }
        clock24 = store.clock24
        viewModelScope.launch { while (true) { delay(20_000); now = System.currentTimeMillis() } }
    }

    // ---- playlists

    var playlists by mutableStateOf(store.playlists())
    var activeId by mutableStateOf(store.activeId())
    var playlistsOpen by mutableStateOf(false)
    var setupOpen by mutableStateOf(false)
    var setupEdit by mutableStateOf<Saved?>(null)
    var setupBusy by mutableStateOf(false)
    var setupMsg by mutableStateOf("")

    val active: Saved? get() = playlists.firstOrNull { it.id == activeId } ?: playlists.firstOrNull()

    private fun startup() {
        val s = active ?: return
        activate(s, resume = store.autoResume)
    }

    /** The text for a provider that turned the app away (HTTP 460, or 429 for too many requests), or null for any other trouble. */
    private fun refusedText(e: Throwable): String? {
        val t = e.message.orEmpty()
        val code = when { "HTTP 460" in t -> "460"; "HTTP 429" in t -> "429, too many requests"; else -> return null }
        return "Your provider refused the request ($code). Check your VPN, and whether another device or app is using the same account."
    }
    private fun friendly(e: Throwable): String = refusedText(e) ?: when (e) {
        is java.net.SocketTimeoutException -> "The server took too long to answer. Try again."
        is java.net.UnknownHostException -> "Can't find that server. Check the address and the network."
        is java.net.ConnectException -> "Can't connect to the server. Check the address and port."
        else -> e.message ?: e.javaClass.simpleName
    }

    private val loadJob = Latest()
    private val epgJob = Latest()

    /** Fetch the playlist; a timeout is tried once more, as a first request often wakes a slow server. */
    private suspend fun fetch(s: Saved): Playlist {
        var last: Exception? = null
        for (attempt in 1..2) {
            try {
                val pl = download {
                    when (s.kind) {
                        "xtream" -> Xtream.live(s.server, s.user, s.pass)
                        "stalker" -> Stalker.load(s.server, s.user)
                        else -> M3u.load(s.server)
                    }
                }
                if (pl.channels.isEmpty()) error("No channels found")
                return pl
            } catch (e: kotlinx.coroutines.CancellationException) { throw e
            } catch (e: java.io.IOException) { last = e; if (attempt == 1) delay(1500) }
        }
        throw last ?: IllegalStateException("Couldn't load the playlist")
    }

    private fun stale(s: Saved, savedAt: Long): Boolean {
        val h = when (s.refresh) { "start" -> 0L; "6h" -> 6L; "12h" -> 12L; "24h" -> 24L; else -> return false }
        return System.currentTimeMillis() - savedAt >= h * 3_600_000L
    }

    private var raw: List<Channel> = emptyList()
    /** Playlist "channels" that are only titles, like ##### NEWS #####. */
    /** A "channel" that is only a title: three or more symbols at either end (##### NEWS #####, ★★★ UK ★★★). Plain loops: this runs on every channel. */
    private fun isHeaderRow(c: Channel): Boolean {
        if (c.vod) return false
        val n = c.name.trim()
        if (n.length < 3) return false
        fun sym(ch: Char, start: Boolean) = !ch.isLetterOrDigit() && !ch.isWhitespace() && ch != '|' && ch != '+' && ch != (if (start) '(' else ')') && ch != (if (start) '[' else ']')
        return (sym(n[0], true) && sym(n[1], true) && sym(n[2], true)) || (sym(n[n.length - 1], false) && sym(n[n.length - 2], false) && sym(n[n.length - 3], false))
    }
    private fun withoutHeaders(l: List<Channel>): List<Channel> = rebaseNums(l.filterNot { isHeaderRow(it) })

    /**
     * The desktop app asks the provider for one category at a time, so each category is numbered from 1.
     * The whole list comes with global numbers instead; count from the category's first channel (heading rows are dropped first, so the first channel is 1).
     * Safe to apply twice, and to a copy saved before this existed.
     */
    private fun rebaseNums(l: List<Channel>): List<Channel> {
        if (l.isEmpty() || l.any { it.streamId == null || it.vod }) return l
        val first = HashMap<String, Int>()
        for (c in l) if (c.num > 0) first[c.group] = minOf(first[c.group] ?: Int.MAX_VALUE, c.num)
        return l.map { val f = first[it.group]; if (it.num > 0 && f != null && f != 1) it.copy(num = it.num - f + 1) else it }
    }
    val logoDir = LogoFolder()
    /** The folder logos are looked for in: the one set in Settings, or the app's own "logos" folder (adb push the pictures there). */
    private fun logoFolder(): java.io.File? =
        ui("logosdir", "").trim().takeIf { it.isNotEmpty() }?.let { java.io.File(it) }
            ?: getApplication<Application>().getExternalFilesDir("logos")?.also { it.mkdirs() }
    private fun tidyNames(l: List<Channel>): List<Channel> {
        val own = parsePrefixes(ui("clean", ""))
        logoDir.configure(logoFolder(), ui("logosfuzzy", "off") == "on", ui("logosprio", "playlist") == "folder")
        if (own.isEmpty() && !logoDir.active) return l
        return l.map {
            var c = it
            if (logoDir.active) { val u = logoDir.pick(c.name, c.logo); if (u != c.logo) c = c.copy(logo = u) }      // from the name as the provider sent it
            val n = if (own.isEmpty()) c.name else cleanWith(c.name, own)
            if (n != c.name) c = c.copy(name = n, rawName = it.name)
            c
        }
    }
    /** Settings > Channels > Clear the picture cache: the logos and posters kept on disk and in memory go; they load again. */
    fun clearPictures() {
        try { val l = coil.Coil.imageLoader(getApplication()); l.memoryCache?.clear(); l.diskCache?.clear() } catch (_: Throwable) {}
        toast("Picture cache cleared. They load again as you browse")
        reclean()
    }
    fun reclean() { if (raw.isNotEmpty()) channels = tidyNames(raw) }

    /** Set when a channel list has just been put in place, so the list starts at the top. */
    var listFresh by mutableStateOf(false)
    private var applied = false

    /** The slow part of taking in a channel list (dropping the heading rows, renumbering, tidying every name: tens of thousands of them), done away from the
     *  main thread so the splash screen keeps moving and the app keeps answering while it runs. */
    private suspend fun prepare(pl: Playlist): Pair<List<Channel>, List<Channel>> = withContext(Dispatchers.Default) {
        val r = withoutHeaders(pl.channels); r to tidyNames(r)
    }

    private fun apply(s: Saved, pl: Playlist, pre: Pair<List<Channel>, List<Channel>>) {
        val firstList = !applied
        if (!applied) { applied = true; listFresh = true; row = 0 }   // only the first list after the app starts
        currentLogin = s.toLogin(); activeId = s.id; store.setActiveId(s.id)
        raw = pre.first; channels = pre.second
        loadEpg(s.epg.ifBlank { pl.epgUrl }, force = false, splash = firstList)   // the start-up screen waits for a due guide only on the first list
        serverOffsetSec = null
        currentLogin?.takeIf { it.kind == "xtream" }?.let { l -> viewModelScope.launch { serverOffsetSec = withContext(Dispatchers.IO) { Vod.serverClockOffset(l) } } }
    }

    // -- how much each playlist holds ------------------------------------------------------
    private val counted = HashSet<String>()
    private fun describeTotals(live: Int, movies: Int, shows: Int, sep: String): String =
        listOf(live to ("channel" to "channels"), movies to ("movie" to "movies"), shows to ("show" to "shows"))
            .filter { it.first > 0 }.joinToString(sep) { (n, w) -> "%,d %s".format(n, if (n == 1) w.first else w.second) }
    /** What the selected playlist holds, as counted when it was last loaded ("" until then). */
    fun contentsText(): String {
        uiRev
        val p = store.pref("totals_${activeId ?: return ""}", "").split(",").mapNotNull { it.toIntOrNull() }
        return if (p.size == 3) describeTotals(p[0], p[1], p[2], "  \u2022  ") else ""
    }
    /** Titles in the saved search index, or as the provider lists them (its whole list is downloaded for that) when there is none. */
    private fun countOf(l: Login, kind: String): Int = vodSearchIdx[vodKey(l, kind)]?.size
        ?: try { java.io.DataInputStream(vodFile(l, kind).inputStream().buffered()).use { VodCompact.savedSize(it, vodKey(l, kind)) } } catch (_: java.io.IOException) { null }
        ?: Vod.count(l, kind)
    /** Counts the channels, movies and shows once per run, keeps the numbers for Settings > Playlists, and says them the first time. */
    private fun countContents(s: Saved, channelCount: Int) {
        if (!counted.add(s.id)) return
        val key = "totals_${s.id}"
        val first = store.pref(key, "").isEmpty()
        val login = s.toLogin()
        viewModelScope.launch {
            var movies = 0; var shows = 0
            if (s.kind == "xtream") withContext(Dispatchers.IO) {
                try { movies = countOf(login, "movie") } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) {}
                try { shows = countOf(login, "series") } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) {}
            }
            store.setPref(key, "$channelCount,$movies,$shows"); uiRev++
            if (first) toast("Found " + describeTotals(channelCount, movies, shows, ", "))
        }
    }

    private fun resetSession() {
        epgJob.cancel(); guideHold = false; importing = false
        playing = null; settingsOpen = false; recOpen = false; searchOpen = false; episodesFor = null; infoItem = null; resumeAsk = null
        vodCats = emptyList(); vodItems = emptyList(); vodKind = ""
        epg = null; epgStatus = ""; tGuide = 0; row = 0; level = 1; railIndex = 1; section = "tv"; guideFull = false; query = ""
        group = null; expandedCode = null      // a start always begins at the top, on All channels
    }

    /** Open a saved playlist: the copy kept on disk shows at once, and is renewed in the background when due. */
    fun activate(s: Saved, resume: Boolean = false, force: Boolean = false) {
        resetSession()
        currentLogin = s.toLogin(); activeId = s.id; store.setActiveId(s.id)
        loading = true; error = null
        loadJob.start(viewModelScope) {
            val cached = if (force) null else withContext(Dispatchers.IO) { PlaylistCache.read(getApplication(), s.id) }
            if (cached != null) {
                apply(s, cached.first, prepare(cached.first)); countContents(s, raw.size); loggedIn = true; loading = false
                if (resume) lastKey?.let { k -> channels.firstOrNull { it.key == k }?.let { playFrom(it, channels) } }
                if (stale(s, cached.second)) {
                    try {
                        val pl = fetch(s)
                        withContext(Dispatchers.IO) { PlaylistCache.write(getApplication(), s.id, pl) }
                        val pre = prepare(pl)
                        val changed = withContext(Dispatchers.Default) { pl != cached.first }
                        if (activeId == s.id) {
                            raw = pre.first; channels = pre.second
                            if (changed) { epgJob.join(); loadEpg(s.epg.ifBlank { pl.epgUrl }, force = false) }      // a guide being downloaded is let finish
                        }
                    } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { }
                }
                return@start
            }
            try {
                val pl = fetch(s)
                withContext(Dispatchers.IO) { PlaylistCache.write(getApplication(), s.id, pl) }
                val pre = prepare(pl)
                if (activeId != s.id) return@start
                apply(s, pl, pre); loggedIn = true
                if (!force) firstSetup(s) else warmLists(s.toLogin())
                countContents(s, raw.size)
                if (resume) lastKey?.let { k -> channels.firstOrNull { it.key == k }?.let { playFrom(it, channels) } }
            } catch (e: kotlinx.coroutines.CancellationException) { throw e
            } catch (e: Exception) { error = friendly(e); loggedIn = false }
            loading = false
        }
    }

    // ---- the first time a playlist is opened: everything is fetched and kept up front, behind a progress screen (see ImportScreen)
    var importing by mutableStateOf(false)
    var importText by mutableStateOf("")
    var importFrac by mutableFloatStateOf(0f)
    private var importSkip = false
    fun skipImport() { importSkip = true; importing = false }

    /** Runs once for a playlist with nothing saved: the film and show groups, the search index (not on a small box) and the guide. */
    private suspend fun firstSetup(s: Saved) {
        val l = s.toLogin()
        importSkip = false
        val steps = ArrayList<Pair<String, suspend () -> Unit>>()
        fun add(label: String, f: suspend () -> Unit) { steps.add(label to f) }
        if (l.kind == "xtream") {
            add("Fetching the movie groups…") { withContext(Dispatchers.IO) { Vod.categories(l, "movie") } }
            add("Fetching the show groups…") { withContext(Dispatchers.IO) { Vod.categories(l, "series") } }
            // (small boxes too: the wait is once, and later film and show searches open from the saved index)
            add("Building the movie search index…") { vodIndex("movie") }
            add("Building the show search index…") { vodIndex("series") }
        }
        add("Loading the TV guide…") {
            // loadEpg was started by apply(); wait for it to finish (or give up after a few minutes)
            var waited = 0
            while (epgStatus.startsWith("Guide: loading") && waited < 240 && !importSkip) { kotlinx.coroutines.delay(500); waited++ }
        }
        importFrac = 0.05f; importText = "Getting your channels…"; importing = true
        try {
            for ((i, st) in steps.withIndex()) {
                if (importSkip) break
                importText = st.first; importFrac = 0.1f + 0.9f * i / steps.size
                try { st.second() } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Throwable) { }
            }
        } finally { if (activeId == s.id) importing = false }
    }

    /** A playlist just added or reloaded: the film and show groups are fetched now, in the background, so those screens open at once the first time. */
    private fun warmLists(l: Login) {
        if (l.kind != "xtream") return
        viewModelScope.launch(Dispatchers.IO) {
            for (k in listOf("movie", "series")) try { Vod.categories(l, k) } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { }
        }
    }

    /** Android says memory is short: what can be read again is let go (the search index only when it is urgent; it comes back from its file in a second or two). */
    fun trimMemory(level: Int) {
        if (level < android.content.ComponentCallbacks2.TRIM_MEMORY_RUNNING_LOW) return
        synchronized(itemCache) { itemCache.clear() }
        detailCache.clear()
        if (level >= android.content.ComponentCallbacks2.TRIM_MEMORY_RUNNING_CRITICAL) vodSearchIdx.clear()
    }
    fun reloadPlaylist() { Vod.forgetLists(); itemCache.clear(); active?.let { activate(it, force = true) } }
    fun usePlaylist(id: String) { playlists.firstOrNull { it.id == id }?.let { playlistsOpen = false; activate(it) } }

    /** Tidy what was typed: a whole provider link becomes server, user and password. */
    private fun tidy(d: Saved): Saved {
        var server = d.server.trim(); var user = d.user.trim(); var pass = d.pass.trim()
        if (d.kind == "xtream") {
            if ("://" !in server) server = "http://$server"
            val q = Regex("""[?&]username=([^&]+)""").find(server)?.groupValues?.get(1)
            val w = Regex("""[?&]password=([^&]+)""").find(server)?.groupValues?.get(1)
            if (q != null && w != null) {
                user = q; pass = w
                server = server.substringBefore("/get.php").substringBefore("/player_api.php").substringBefore("/xmltv.php").substringBefore("?")
            }
            server = server.trimEnd('/')
        }
        return d.copy(server = server, user = user, pass = pass, name = d.name.trim().ifEmpty { hostOf(server) }, epg = splitGuideUrls(d.epg).joinToString(" "))
    }

    fun openSetup(edit: Saved?) { setupEdit = edit; setupMsg = ""; setupBusy = false; setupOpen = true }
    fun closeSetup() { if (!setupBusy) setupOpen = false }

    /** Check the login, then save it (a new playlist is switched to; an edited one only if it is in use). */
    fun signIn(draft: Saved, editing: Boolean) {
        if (draft.server.isBlank()) { setupMsg = "Enter the server address first."; return }
        val d = tidy(draft)
        setupBusy = true; setupMsg = "Checking the login..."
        viewModelScope.launch {
            try {
                val pl = fetch(d)
                withContext(Dispatchers.IO) { PlaylistCache.write(getApplication(), d.id, pl) }
                if (!editing || d.id == activeId) loading = true      // (until the list is in place: otherwise the "couldn't load" page shows for a moment)
                playlists = if (editing) playlists.map { if (it.id == d.id) d else it } else playlists + d
                store.setPlaylists(playlists)
                setupOpen = false
                if (!editing || d.id == activeId) {
                    val pre = prepare(pl)
                    loadJob.take(currentCoroutineContext().job)
                    resetSession(); apply(d, pl, pre); loggedIn = true; loading = false; error = null; playlistsOpen = false
                    if (!editing) firstSetup(d) else warmLists(d.toLogin())      // a new playlist: everything is fetched and kept now, behind a progress screen
                    countContents(d, raw.size)
                }
            } catch (e: kotlinx.coroutines.CancellationException) { throw e
            } catch (e: Exception) { setupMsg = friendly(e); loading = false; if (!loggedIn) error = friendly(e)
            } finally { setupBusy = false }
        }
    }

    fun removePlaylist(id: String) {
        playlists = playlists.filter { it.id != id }
        store.setPlaylists(playlists)
        PlaylistCache.delete(getApplication(), id)
        if (id == activeId) {
            val next = playlists.firstOrNull()
            if (next != null) activate(next)
            else { loadJob.cancel(); resetSession(); channels = emptyList(); loggedIn = false; currentLogin = null; activeId = null; store.setActiveId(null) }
        }
        if (playlists.isEmpty()) { playlistsOpen = false; setupOpen = false; settingsOpen = false }   // back to the first-run "add your playlist" screen
    }

    // ---- lists

    private var lastSavedGroup: String? = store.lastGroup
    private val saveGroupH = android.os.Handler(android.os.Looper.getMainLooper())
    private val saveGroupRun = Runnable { store.lastGroup = lastSavedGroup }
    fun selectGroup(g: String?) {
        if (g != group) { row = 0; listFresh = true }
        group = g; val lg = if (g == G_SEARCH) null else g
        // written once the browsing pauses: a save on every step goes to disk each time
        if (lg != lastSavedGroup) { lastSavedGroup = lg; saveGroupH.removeCallbacks(saveGroupRun); saveGroupH.postDelayed(saveGroupRun, 1500L) }
        // moving over a header does not open it; being in one of its groups keeps it open; anywhere else closes it
        val inside = if (g != null && !g.startsWith("*")) openCode(g) else null
        val header = if (g != null && g.startsWith(G_CODE)) g.removePrefix(G_CODE) else null
        if (inside != null) expandedCode = inside else if (header == null || header != expandedCode) expandedCode = null
    }
    /** OK on a country / content header: open it out, or fold it away again. */
    fun toggleCode(c: String) { expandedCode = if (expandedCode == c) null else c }

    /** Name order and favourites-first inside a group, when chosen in Settings. */
    private fun arranged(l: List<Channel>): List<Channel> {
        var r = l
        if (ui("sortby", "playlist") == "name") r = r.sortedBy { it.name.lowercase() }
        if (ui("favfirst", "off") == "on") { val f = favs; r = r.sortedBy { if (it.key in f) 0 else 1 } }
        return r
    }
    private class CfKey(val src: List<Channel>, val g: String?, val q: String, val hidden: Set<String>, val favLists: Any?, val recents: Any?, val opts: String)
    private var cfKey: CfKey? = null
    private var cfVal: List<Channel> = emptyList()
    /** The channels of a group, kept from the last time: the list is asked for again and again while the same group is on screen. */
    fun channelsFor(g: String?, q: String): List<Channel> {
        val k = CfKey(channels, g, q, hidden, favLists, recents, ui("sortby", "playlist") + ui("favfirst", "off") + ui("groupby", "off"))
        val o = cfKey
        if (o != null && o.src === k.src && o.g == k.g && o.q == k.q && o.hidden == k.hidden && o.favLists === k.favLists && o.recents === k.recents && o.opts == k.opts) return cfVal
        val r = channelsBuild(g, q); cfKey = k; cfVal = r; return r
    }
    /** Channels whose name or group holds every word of [q], in list order, [limit] at most. Makes no copy of any name; safe off the main thread. */
    fun searchChannels(q: String, limit: Int, alive: () -> Boolean = { true }): List<Channel> {
        val toks = q.split(' ').filter { it.isNotBlank() }
        if (toks.isEmpty()) return emptyList()
        val out = ArrayList<Channel>()
        var i = 0
        for (c in channels) {
            if ((++i and 1023) == 0 && !alive()) return emptyList()
            if (toks.all { c.name.contains(it, ignoreCase = true) || c.group.contains(it, ignoreCase = true) }) { out += c; if (out.size >= limit) break }
        }
        return out
    }
    private fun channelsBuild(g: String?, q: String): List<Channel> =
        if (g == G_FAV || g == G_RECENT || g == G_SEARCH || (g != null && g.startsWith(G_LIST))) channelsRaw(g, q) else arranged(channelsRaw(g, q))
    private fun channelsRaw(g: String?, q: String): List<Channel> = when (g) {
        null -> { val hid = hidden; if (hid.isEmpty()) channels else byGroup().entries.filter { it.key !in hid }.flatMap { it.value } }
        G_FAV -> favChannels(0)
        G_RECENT -> { val by = byKey(); recents.mapNotNull { by[it] } }
        G_SEARCH -> {
            val toks = q.lowercase().split(' ').filter { it.isNotBlank() }
            if (toks.isEmpty()) emptyList()
            else channels.filter { c -> val h = (c.name + " " + c.group).lowercase(); toks.all { it in h } }.take(300)
        }
        else -> if (g != null && g.startsWith(G_CODE)) {
            // decided once per group name, not once per channel: a playlist has tens of thousands of channels and a few hundred groups
            val by = ui("groupby", "off"); val c = g.removePrefix(G_CODE); val hid = hidden
            byGroup().entries.filter { it.key !in hid && Groups.codeOf(it.key, by) == c }.flatMap { it.value }
        } else if (g != null && g.startsWith(G_LIST)) favChannels(favLists.indexOfFirst { it.name == g.removePrefix(G_LIST) })
        else byGroup()[g].orEmpty()
    }
    private var byKeySrc: List<Channel>? = null
    private var byKeyVal: Map<String, Channel> = emptyMap()
    /** Each channel by its key; built once per list. */
    private fun byKey(): Map<String, Channel> { val c = channels; if (byKeySrc !== c) { byKeyVal = c.associateBy { it.key }; byKeySrc = c }; return byKeyVal }
    private var byGroupSrc: List<Channel>? = null
    private var byGroupVal: Map<String, List<Channel>> = emptyMap()
    /** The channels of each group, in the playlist's order; built once per list. */
    private fun byGroup(): Map<String, List<Channel>> { val c = channels; if (byGroupSrc !== c) { byGroupVal = c.groupBy { it.group }; byGroupSrc = c }; return byGroupVal }

    /** The channels of one favourite list, in the order the list keeps. */
    fun favChannels(i: Int): List<Channel> {
        val keys = favLists.getOrNull(i)?.keys ?: return emptyList()
        val by = byKey()
        return keys.mapNotNull { by[it] }
    }

    fun toggleFav(c: Channel) {
        saveLists(if (c.key in favs) favLists.map { it.copy(keys = it.keys - c.key) }
                  else favLists.mapIndexed { i, f -> if (i == 0) f.copy(keys = f.keys + c.key) else f })
    }

    fun toggleAutoResume(v: Boolean) { autoResume = v; store.autoResume = v }

    fun cycleGuideHours() {
        val steps = listOf(6, 12, 24, 0)
        guideHours = steps[(steps.indexOf(guideHours) + 1) % steps.size]
        store.guideHours = guideHours
    }
    fun stepGuideHours(d: Int) {
        val steps = listOf(6, 12, 24, 0)
        guideHours = steps[(steps.indexOf(guideHours).coerceAtLeast(0) + d + steps.size) % steps.size]
        store.guideHours = guideHours
    }
    /**
     * Settings > Reset everything: forgets every setting, playlist, favourite, history entry and resume point, deletes the lists, guide and
     * pictures kept on disk, then starts the app again as if it had just been installed. Recordings (and the folders you chose for logos or
     * recordings) are kept: they are your files.
     */
    fun resetEverything() {
        val app = getApplication<Application>()
        viewModelScope.launch(Dispatchers.IO) {
            try { store.wipe() } catch (e: Throwable) { android.util.Log.w("Armchair", "reset: settings not cleared: $e") }
            fun empty(d: java.io.File?, keep: Set<String>) {
                d?.listFiles()?.forEach { f -> if (f.name !in keep) try { f.deleteRecursively() } catch (_: Throwable) {} }
            }
            empty(app.filesDir, setOf("Recordings"))        // the lists, the guide index, saved copies (recordings can live here on a box with no card)
            empty(app.cacheDir, emptySet())                 // pictures, TMDB answers
            val pm = app.packageManager
            val again = pm.getLaunchIntentForPackage(app.packageName) ?: pm.getLeanbackLaunchIntentForPackage(app.packageName)
            withContext(Dispatchers.Main) {
                again?.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK or android.content.Intent.FLAG_ACTIVITY_CLEAR_TASK)
                if (again != null) app.startActivity(again)
                android.os.Process.killProcess(android.os.Process.myPid())      // the new start reads nothing from this one
            }
        }
    }
    fun resetSettings() {
        toggleAutoResume(false); guideHours = 24; store.guideHours = 24
        for (k in listOf("cset","favrow","recprev","searchprev","savesearch","keepon","recpath","theme","accent","appicon","corners","poster","stream","buffer","skip","aspect","fps","alang","slang","slang2","subs","subsize","subpos","subcolour","subbox","vidclocksize","sortby","favfirst","epgshift","epgdays","epgdesc","epgextra","adecoder","udpproxy","logosprio","logosdir","logosfuzzy","uitrans","reconnect","rewind","surround","ua","clean","vodclean","vodprefixes","vodgroups","preview","menu","previewsize","info","usecustom","cbg","ctext","csurface","caccent","motion","backexit","backfull","backplay","privfav","privcont","private","hudsecs","vidclock","blackswitch","histdelay","skipbtn","skip","recentrow","font","navsound","navvol","histrange","vodview","recdir","decoder","normalise","passthrough","groupby","grouporder","pins","layoutstyle","rowlist","rowtitles","guidelite","guidespan","previewside","reclimit","prerec","recommend","interface","touchsize","themeshade","movieinfo","trailers","recrating","listrows","listtext","listwidth","poster","info","tmdb","tmdbmode","tmdbeps","tmdbinfo","tmdblang","imdb","exportkey","updates")) store.setPref(k, "")
        Th.load(store); uiRev++; refreshRecCats(); reclean()
        clock24 = true; store.clock24 = true; sortAz = false; store.sortAz = false; showAllGroups()
    }
    fun toggleClock() { clock24 = !clock24; store.clock24 = clock24 }
    fun toggleSort() { sortAz = !sortAz; store.sortAz = sortAz }
    fun toggleHidden(g: String) {
        hidden = if (g in hidden) hidden - g else hidden + g
        store.setHiddenGroups(hidden)
        if (group == g) selectGroup(null)
    }
    fun showAllGroups() { hidden = emptySet(); store.setHiddenGroups(hidden) }
    fun clearFavs() { saveLists(favLists.map { it.copy(keys = emptyList()) }) }

    private fun saveLists(l: List<FavList>) { favLists = l; store.setFavLists(l) }
    fun inList(i: Int, key: String) = favLists.getOrNull(i)?.keys?.contains(key) == true
    fun toggleInList(i: Int, key: String) = saveLists(favLists.mapIndexed { n, f ->
        if (n != i) f else if (key in f.keys) f.copy(keys = f.keys - key) else f.copy(keys = f.keys + key) })
    fun newList(): Int {
        var n = favLists.size + 1
        while (favLists.any { it.name == "List $n" }) n++
        saveLists(favLists + FavList("List $n", emptyList()))
        return favLists.size - 1
    }
    fun renameList(i: Int, name: String) {
        val nm = name.trim()
        if (i <= 0 || nm.isEmpty() || favLists.any { it.name == nm }) return
        saveLists(favLists.mapIndexed { n, f -> if (n == i) f.copy(name = nm) else f })
        if (group?.startsWith(G_LIST) == true) selectGroup(null)
    }
    fun deleteList(i: Int) { if (i > 0) { saveLists(favLists.filterIndexed { n, _ -> n != i }); if (group?.startsWith(G_LIST) == true) selectGroup(null) } }
    fun removeFromList(i: Int, keys: Set<String>) = saveLists(favLists.mapIndexed { n, f -> if (n == i) f.copy(keys = f.keys.filter { it !in keys }) else f })
    fun moveToList(from: Int, to: Int, key: String) = saveLists(favLists.mapIndexed { n, f ->
        when (n) { from -> f.copy(keys = f.keys - key); to -> if (key in f.keys) f else f.copy(keys = f.keys + key); else -> f } })
    fun reorder(i: Int, from: Int, to: Int) = saveLists(favLists.mapIndexed { n, f ->
        if (n != i || from !in f.keys.indices || to !in f.keys.indices) f
        else f.copy(keys = f.keys.toMutableList().also { it.add(to, it.removeAt(from)) }) })
    private var recentAt: Map<String, Long> = store.recentTimes()
    /** What was searched for, newest first. */
    var recentSearches by mutableStateOf(store.searches())
    fun addSearch(q: String) {
        val t = q.trim().replace('\u001f', ' ')
        if (t.length < 2 || ui("savesearch", "on") != "on" || ui("private", "off") == "on") return
        recentSearches = (listOf(t) + recentSearches.filter { !it.equals(t, ignoreCase = true) }).take(12)
        store.setSearches(recentSearches)
    }
    fun clearSearches() { recentSearches = emptyList(); store.setSearches(emptyList()) }
    fun clearRecents() { recents = emptyList(); store.setRecents(recents); recentAt = emptyMap(); store.setRecentTimes(recentAt) }
    /** Forget what was watched in the last [seconds] (0 = everything). */
    fun clearRecentsSince(seconds: Long) {
        val before = recents.size + contM.size + contS.size + taste().size
        clearContinueSince(if (seconds == 0L) 0L else System.currentTimeMillis() - seconds * 1000)
        if (seconds == 0L) { clearRecents(); clearSearches() }
        else {
            val cut = System.currentTimeMillis() - seconds * 1000
            recents = recents.filter { (recentAt[it] ?: 0L) < cut }
            recentAt = recentAt.filterKeys { it in recents }
            store.setRecents(recents); store.setRecentTimes(recentAt)
        }
        val gone = before - (recents.size + contM.size + contS.size + taste().size)
        showClearNote(if (gone > 0) "Cleared $gone item${if (gone == 1) "" else "s"}  \u2713" else "Nothing to clear here  \u2713")
    }

    /** What the Clear row says for a few seconds afterwards, so it is clear it worked. */
    /** What Export / Import settings last did, shown on their rows. */
    var backupNote by mutableStateOf("")
    private val notExported = setOf("private", "recprev", "searchprev", "recdir", "recpath", "histrange", "cset_tmp", "tmdbkey", "exportkey")
    private fun isTotals(k: String) = k.startsWith("totals_")
    private fun settingsFile(): java.io.File = java.io.File(getApplication<Application>().getExternalFilesDir(null) ?: getApplication<Application>().filesDir, "ArmchairIPTV-settings.json")
    fun exportSettings() {
        backupNote = try {
            val o = JSONObject(); store.allPrefs().filterKeys { it !in notExported && !isTotals(it) }.forEach { (k, v) -> o.put(k, v) }
            if (ui("exportkey", "off") == "on" && tmdbKey().isNotEmpty()) o.put("tmdbkey", tmdbKey())      // only when asked: it is a secret in a plain file
            val f = settingsFile()
            f.writeText(JSONObject().put("app", "ArmchairIPTV").put("settings", o).toString(2))
            "Saved to ${f.absolutePath}"
        } catch (e: Exception) { "Couldn't save: ${e.message}" }
    }
    fun importSettings() {
        backupNote = try {
            val f = settingsFile()
            if (!f.exists()) "No settings file at ${f.absolutePath}" else {
                val o = JSONObject(f.readText()).getJSONObject("settings")
                var n = 0
                for (k in o.keys()) if ((k !in notExported || k == "tmdbkey") && !isTotals(k)) { store.setPref(k, o.optString(k)); n++ }
                setUi("", "")
                "Imported $n settings"
            }
        } catch (e: Exception) { "That isn't a settings file the app can read" }
    }
    var clearNote by mutableStateOf("")
    private var clearNoteJob: Job? = null
    private fun showClearNote(t: String) {
        clearNote = t; clearNoteJob?.cancel()
        clearNoteJob = viewModelScope.launch { delay(6000); clearNote = "" }
    }

    /** Continue watching, resume points and watched ticks go with the history. */
    private fun clearContinueSince(cut: Long) {
        // titles whose stamp is in the cleared range (or all of them), before the stamps themselves go
        fun keep(l: List<String>) = if (cut == 0L) emptyList() else l.filter { store.contStamp(it.substringBefore('\u001e')).let { ts -> ts < cut } }
        contM = keep(contM); contS = keep(contS)
        store.setContinueList("movie", contM); store.setContinueList("series", contS)
        store.clearWatchedSince(cut)
        val t = taste(); t.removeAll { cut == 0L || it.at >= cut }; saveTaste()
        if (vodCats.getOrNull(vodCat)?.id.let { it == "*cont" || it == "*rec" }) selectVodCat(vodCat, now = true)
        uiRev++
    }

    // ---- guide

    private var epgUrl: String? = null

    // ---- updates: look at GitHub's releases, offer a newer one, and on Yes download it, check it and hand it to Android's installer ----
    /** "" (nothing shown), "offer", "working" or "failed": what the update dialog shows. */
    var updPhase by mutableStateOf("")
    var updText by mutableStateOf("")
    var updFrac by mutableFloatStateOf(-1f)
    var updIdx by mutableIntStateOf(0)
    var updateNote by mutableStateOf("")     // the Settings row's line
    var updOffer: Updater.Offer? = null
    private var updBusy = false
    @Volatile private var updCancel = false
    val appVersionName: String get() = try { getApplication<Application>().packageManager.getPackageInfo(getApplication<Application>().packageName, 0).versionName ?: "" } catch (_: Exception) { "" }
    fun updTitle(): String = when (updPhase) {
        "offer" -> "ArmchairIPTV ${updOffer?.version ?: ""} is available"
        "working" -> "Updating to ${updOffer?.version ?: ""}"
        "failed" -> "The update did not work"
        else -> ""
    }
    /** The dialog's choices: (id, label). */
    fun updRows(): List<Pair<String, String>> = when (updPhase) {
        "offer" -> listOf((if (updOffer?.canInstall == true) "install" to "Update now" else "page" to "Open the release page"), "later" to "Not now", "skip" to "Skip this version")
        "failed" -> listOf("page" to "Open the release page", "later" to "Close")
        "working" -> if (updFrac >= 0f && updFrac < 1f) listOf("cancel" to "Cancel") else emptyList()
        else -> emptyList()
    }
    private fun updSet(phase: String, text: String = "", frac: Float = -1f) { updPhase = phase; updText = text; updFrac = frac; updIdx = 0 }
    fun updAct(id: String) {
        when (id) {
            "cancel" -> updCancel = true
            "later" -> if (updPhase != "working") updSet("")
            "skip" -> { updOffer?.let { store.setPref("update_skip", it.version) }; updSet("") }
            "page" -> { openReleasePage(); updSet("") }
            "install" -> installUpdate()
        }
    }
    private fun openReleasePage() {
        val page = updOffer?.release?.page?.ifEmpty { null } ?: "https://github.com/Lds502/ArmchairIPTV/releases"
        try { getApplication<Application>().startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW, android.net.Uri.parse(page)).addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)) }
        catch (_: Exception) { toast("No browser here. The release is at github.com/Lds502/ArmchairIPTV/releases") }
    }
    /** Looks at GitHub. Not [manual]: only when the setting is on and at most once a day, and it says nothing when there is nothing new. */
    fun checkForUpdate(manual: Boolean) {
        if (updBusy || updPhase == "working") return
        if (!manual) {
            if (ui("updates", "on") != "on") return
            val last = store.pref("update_last", "0").toLongOrNull() ?: 0L
            val now = System.currentTimeMillis()
            if (now - last in 0L until 86_400_000L) return
        }
        updBusy = true
        if (manual) updateNote = "Looking for a newer version..."
        viewModelScope.launch {
            var err = ""
            var found: Updater.Offer? = null
            withContext(Dispatchers.IO) {
                try {
                    java.io.File(getApplication<Application>().cacheDir, "update").deleteRecursively()      // a download from an earlier update
                    val req = okhttp3.Request.Builder().url(Updater.RELEASES_URL).header("User-Agent", "ArmchairIPTV").header("Accept", "application/vnd.github+json").build()
                    Http.client.newCall(req).execute().use { r ->
                        if (!r.isSuccessful) err = if (r.code == 403 || r.code == 429) "GitHub says too many requests, try again later" else "GitHub answered ${r.code}"
                        else {
                            val list = Updater.parseReleases(r.body?.string() ?: "")
                            if (list.isEmpty()) err = "GitHub sent something that is not a release list" else found = Updater.pick(list, appVersionName, true)
                        }
                    }
                } catch (e: Exception) { err = "Can't reach GitHub: ${e.message}" }
            }
            updBusy = false
            if (err.isEmpty()) store.setPref("update_last", System.currentTimeMillis().toString()) else Dbg.i("armchair") { "Update check: $err" }
            val offer = found
            updateNote = ""
            if (err.isNotEmpty()) { if (manual) updateNote = err; return@launch }
            if (offer == null) { if (manual) updateNote = "You have the newest version ($appVersionName)"; return@launch }
            if (!manual && store.pref("update_skip", "") == offer.version) return@launch
            updOffer = offer
            if (!manual && playing != null) { toast("Version ${offer.version} is out. Settings, System, Check for updates"); return@launch }   // never over a programme
            val notes = Updater.plainNotes(offer.release.notes)
            val how = if (offer.canInstall) "Yes downloads it, checks it and opens Android's installer, which asks you to confirm." else "This release has no file this app can install by itself, so Yes opens the release page."
            updSet("offer", (if (notes.isEmpty()) "" else notes + "\n\n") + how)
        }
    }
    private fun installUpdate() {
        val offer = updOffer ?: return
        val file = offer.file ?: return
        val sums = offer.sums ?: return
        val ctx = getApplication<Application>()
        if (recording.isNotEmpty()) { updSet("failed", "A recording is running. Stop it first, then update."); return }
        if (!Updater.fromGithub(file.url) || !Updater.fromGithub(sums.url)) { updSet("failed", "The release points somewhere other than GitHub, so it was not downloaded."); return }
        if (android.os.Build.VERSION.SDK_INT >= 26 && !ctx.packageManager.canRequestPackageInstalls()) {
            updText = "Android needs your permission first. Switch on \"Allow from this source\" for ArmchairIPTV on the screen that opens, press Back, then choose Update now again."
            try { ctx.startActivity(android.content.Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, android.net.Uri.parse("package:${ctx.packageName}")).addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)) }
            catch (_: Exception) { updSet("failed", "This device has no screen for that permission. Install the file from the release page instead.") }
            return
        }
        updCancel = false
        updSet("working", "Getting the checksums...", 0f)
        viewModelScope.launch {
            val dir = java.io.File(ctx.cacheDir, "update")
            val apk = java.io.File(dir, Updater.APK_NAME)
            var err = ""
            withContext(Dispatchers.IO) {
                try {
                    dir.mkdirs(); apk.delete()
                    val want = Http.client.newCall(okhttp3.Request.Builder().url(sums.url).header("User-Agent", "ArmchairIPTV").build()).execute().use { r ->
                        if (!r.isSuccessful) error("the checksum list answered ${r.code}")
                        Updater.checksumFor(r.body?.string() ?: "", file.name)
                    }
                    if (want.isEmpty()) error("the checksum list does not mention ${file.name}")
                    updText = "Downloading..."; updFrac = 0f
                    val md = java.security.MessageDigest.getInstance("SHA-256")
                    var got = 0L
                    Http.client.newCall(okhttp3.Request.Builder().url(file.url).header("User-Agent", "ArmchairIPTV").build()).execute().use { r ->
                        if (!r.isSuccessful) error("the download answered ${r.code}")
                        val body = r.body ?: error("the download was empty")
                        val total = if (body.contentLength() > 0) body.contentLength() else file.size
                        var shown = -1
                        body.byteStream().use { input -> apk.outputStream().use { out ->
                            val buf = ByteArray(1 shl 16)
                            while (true) {
                                if (updCancel) { err = "cancelled"; break }
                                val n = input.read(buf)
                                if (n < 0) break
                                out.write(buf, 0, n); md.update(buf, 0, n); got += n
                                val pct = if (total > 0) (got * 100 / total).toInt().coerceIn(0, 99) else (got shr 20).toInt()
                                if (pct != shown) { shown = pct; updText = if (total > 0) "Downloading... $pct%" else "Downloading... $pct MB"; updFrac = if (total > 0) (got.toFloat() / total).coerceIn(0f, 0.99f) else 0f }
                            }
                        } }
                    }
                    if (err.isEmpty()) {
                        if (file.size > 0 && got != file.size) error("the download is incomplete")
                        if (Updater.hex(md.digest()) != want) error("the download does not match its checksum, so it was not installed")
                    }
                } catch (e: Exception) { err = e.message ?: "unknown error" }
                if (err.isNotEmpty()) apk.delete()
            }
            if (err == "cancelled") { updSet(""); return@launch }
            if (err.isNotEmpty()) { Dbg.i("armchair") { "Update failed: $err" }; updSet("failed", err.replaceFirstChar { it.uppercase() } + "."); return@launch }
            updSet("working", "Opening Android's installer...", 1f)
            try {
                val uri = if (android.os.Build.VERSION.SDK_INT >= 24) androidx.core.content.FileProvider.getUriForFile(ctx, "${ctx.packageName}.update", apk) else android.net.Uri.fromFile(apk)
                ctx.startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW).setDataAndType(uri, "application/vnd.android.package-archive")
                    .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK or android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION))
                updSet("")
                toast("Confirm the update in Android's installer. The app closes while it installs; open it again afterwards")
            } catch (e: Exception) { updSet("failed", "Android's installer would not open: ${e.message}. The file is checked but not installed.") }
        }
    }
    fun refreshGuide() { toast("Fetching the guide…"); loadEpg(epgUrl, force = true) }
    fun toast(msg: String) { android.widget.Toast.makeText(getApplication(), msg, android.widget.Toast.LENGTH_SHORT).show() }
    fun clearGuideCache() {
        EpgLoader.clearCache(getApplication()); epg = null
        epgStatus = "Cleared, fetching again…"; toast("Guide cache cleared. Fetching the guide again…")
        loadEpg(epgUrl, force = true)
    }
    fun reshiftGuide() { applyGuidePrefs(); loadEpg(epgUrl, force = false) }
    /** The guide's time shift, how far back it keeps programmes, and whether it keeps descriptions (Settings > Guide). */
    private fun applyGuidePrefs() {
        Xmltv.shiftMs = (ui("epgshift", "0").toLongOrNull() ?: 0L) * 60_000L
        val days = ui("epgdays", "0").toLongOrNull() ?: 0L
        Xmltv.pastMs = if (days <= 0L) 6 * 3600_000L else days * 24 * 3600_000L
        Xmltv.keepDesc = ui("epgdesc", "on") != "off"      // on everywhere unless Settings > Guide turns them off (they are most of a big guide's memory)
        Xmltv.aheadMs = if (lowEnd) 26 * 3600_000L else 36 * 3600_000L
    }

    fun loadEpg(url: String?, force: Boolean, splash: Boolean = false) {
        epgUrl = url
        applyGuidePrefs()
        val own = url
        // the playlist's own guide, then Settings > Guide > Extra guide links
        val url = (splitGuideUrls(own) + splitGuideUrls(ui("epgextra", "")).filter { it !in own.orEmpty() }).joinToString(" ").ifBlank { null }
        epgJob.cancel()
        if (url.isNullOrBlank()) { guideHold = false; epgStatus = "No guide address from this provider"; return }
        // At start-up a guide that is due (or "every time the app starts", or none yet) downloads while the splash screen waits, for up to 45 s
        val hold = splash && (force || EpgLoader.due(getApplication(), url, guideHours * 3_600_000L))
        guideHold = hold
        if (hold) { viewModelScope.launch { kotlinx.coroutines.delay(45_000L); guideHold = false } }
        epgStatus = "Guide: loading…"
        epgJob.start(viewModelScope) {
            try {
                // let the first screens draw before the heavy guide parse starts, and keep it off the UI's CPU share
                if (!force && !hold) kotlinx.coroutines.delay(if (EpgLoader.hasSavedIndex(getApplication())) 700L else 2500L)   // a saved index loads in a second, so there is little to wait out
                val chs = channels
                val idx = download {
                    val t = Thread.currentThread(); val old = t.priority
                    t.priority = Thread.MIN_PRIORITY
                    try { EpgLoader.load(getApplication(), url, chs, force, guideHours * 3_600_000L) } finally { t.priority = old }
                }
                quiet(1200L)   // the rows redraw with the guide: not in the middle of a scroll
                epg = idx
                epgStatus = "Guide: ${idx.channelCount} channels"
            } catch (e: kotlinx.coroutines.CancellationException) { throw e
            } catch (e: Exception) {
                epgStatus = "Guide unavailable: ${e.message ?: e.javaClass.simpleName}"
            }
            guideHold = false
        }
    }

    fun nowNext(c: Channel): Pair<Programme?, Programme?> {
        val g = epg ?: return null to null
        val n = g.now(c, now)
        return n to g.after(c, n?.stop ?: now)
    }

    // ---- movies and shows

    var vodCats by mutableStateOf<List<VodCat>>(emptyList())
    var vodCat by mutableIntStateOf(0)
    var vodItems by mutableStateOf<List<VodItem>>(emptyList())
    var vodIdx by mutableIntStateOf(0)
    var vodBusy by mutableStateOf(false)
    var vodMsg by mutableStateOf("")
    private var vodKind = ""
    var vodFavM by mutableStateOf(store.vodFavs("movie"))
    var vodFavS by mutableStateOf(store.vodFavs("series"))
    var episodesFor by mutableStateOf<VodItem?>(null)
    var episodes by mutableStateOf<List<Episode>>(emptyList())
    var epsBusy by mutableStateOf(false)
    var epsMsg by mutableStateOf("")
    var contM by mutableStateOf(store.continueList("movie"))
    var contS by mutableStateOf(store.continueList("series"))
    /** Started while private viewing was on: never kept, even if it is switched off before the end. */
    private var playPrivate = false
    private var playingItem: VodItem? = null
    private var playingEpId: String? = null
    fun progress(id: String): Pair<Long, Long>? { uiRev; return store.vodProgress(id) }
    fun watched(id: String): Boolean { uiRev; return store.watched(id) }
    fun lastEpisodeOf(showId: String) = store.lastEpisode(showId)

    /** Where a film or episode stands: kept to resume, and listed under Continue watching. */
    fun saveProgress(ch: Channel, pos: Long, dur: Long) {
        if (ch.id.startsWith("rec:")) {
            if (!isPrivate && dur > 0 && pos >= 0) { if (dur - pos < 60_000 || pos > dur * 0.95) store.clearVodProgress(ch.id) else if (pos > 15_000) store.setVodProgress(ch.id, pos, dur) }
            return
        }
        val item = playingItem ?: return
        if (isPrivate || playPrivate || !ch.vod || dur <= 0 || pos < 0) return
        val done = dur - pos < 60_000 || pos > dur * 0.95
        val kind = item.kind
        store.setContStamp(item.id)
        noteTaste(item, pos, dur)
        if (done) {
            store.clearVodProgress(ch.id); store.setWatched(ch.id, true)
            if (kind == "movie") { val l = (if (kind == "movie") contM else contS).filter { it.substringBefore('\u001e') != item.id }; contM = l; store.setContinueList(kind, l) }
        } else if (pos > 15_000) {
            store.setVodProgress(ch.id, pos, dur)
            val old = if (kind == "movie") contM else contS
            val l = (listOf(Vod.encode(item)) + old.filter { it.substringBefore('\u001e') != item.id }).take(40)
            if (kind == "movie") contM = l else contS = l
            store.setContinueList(kind, l)
        }
        playingEpId?.let { if (kind == "series") store.setLastEpisode(item.id, it) }
    }

    // ---- Recommended for you
    /** On in Settings, and not in private viewing. */
    private val recActive: Boolean get() = ui("recommend", "on") == "on" && !isPrivate
    private var tasteFor = "\u0000"
    private var tasteList: MutableList<Reco.Entry> = ArrayList()
    private fun taste(): MutableList<Reco.Entry> {
        val pid = activeId ?: ""
        if (tasteFor != pid) { tasteList = Reco.decode(store.taste(pid)); tasteFor = pid }
        return tasteList
    }
    private fun saveTaste() { store.setTaste(tasteFor, Reco.encode(tasteList)) }
    private var tasteSaved = 0L
    private val metaMem = HashMap<String, Reco.Meta>()      // what the provider said about a film, kept while the app runs
    private fun metaFor(i: VodItem): Reco.Meta {
        val own = Reco.metaOf(i)
        if (own.hasFacets) return own
        val d = detailCache[i.kind + i.id]?.let { Reco.metaOf(it) }?.takeIf { it.hasFacets }
        return d ?: metaMem[i.kind + i.id] ?: own

    }

    /** The film or show now playing counts towards your taste, by how far you got. */
    private fun noteTaste(item: VodItem, pos: Long, dur: Long) {
        if (!recActive || pos < 30_000) return
        val t = taste()
        val was = kindReady(item.kind)
        val cat = if (vodItems.any { it.kind == item.kind && it.id == item.id }) vodCats.getOrNull(vodCat)?.id.orEmpty().let { if (it.startsWith("*")) "" else it } else ""
        Reco.record(t, item, metaFor(item), if (dur > 0) pos.toDouble() / dur else minOf(0.9, pos / 3_600_000.0), if (item.kind == "series") playingEpId else null, cat)
        homeRecAt = 0L
        saveTaste()          // called only every few seconds and on leaving, so it can be kept every time
        if (!was && kindReady(item.kind)) {
            toast("Recommended for you has enough to suggest from now")
            if (vodCats.getOrNull(vodCat)?.id == "*rec") selectVodCat(vodCat, now = true)
        }
    }

    /** The group list in the order just chosen (provider's, A to Z or grouped), keeping the same group selected. */
    fun reorderVodCats() {
        if (vodRaw.isEmpty() || vodKind.isEmpty()) return
        val cur = vodCats.getOrNull(vodCat)?.id
        vodBase = vodBase.filter { it.id.startsWith("*") } + Vod.orderCats(vodRaw, ui("vodgroups", "provider"))
        vodCats = withRec(vodBase)
        val i = vodCats.indexOfFirst { it.id == cur }
        if (i >= 0) vodCat = i
    }

    /** Show or hide the Recommended entry now (the setting or private viewing changed). */
    fun refreshRecCats() {
        if (vodBase.isEmpty() || vodKind.isEmpty()) return
        val cur = vodCats.getOrNull(vodCat)?.id
        val next = withRec(vodBase)
        if (next.map { it.id } == vodCats.map { it.id }) { if (cur == "*rec") selectVodCat(vodCat, now = true); return }
        vodCats = next
        val i = next.indexOfFirst { it.id == cur }
        if (i >= 0) vodCat = i else selectVodCat(0, now = true)
    }
    /** The provider's categories with the lead ones: private viewing hides Recommended, and Favourites and Continue watching unless Privacy lets them show. */
    private fun withRec(base: List<VodCat>): List<VodCat> {
        var cats = base.filter { it.id != "*rec" }
        if (isPrivate) {
            if (ui("privfav", "off") != "on") cats = cats.filter { it.id != "*fav" }
            if (ui("privcont", "off") != "on") cats = cats.filter { it.id != "*cont" }
            return cats
        }
        if (ui("recommend", "on") != "on") return cats
        val i = cats.indexOfFirst { it.id == "*cont" }
        return if (i < 0) cats else cats.take(i + 1) + VodCat("*rec", "Recommended for you") + cats.drop(i + 1)
    }
    private var vodBase: List<VodCat> = emptyList()
    private var vodRaw: List<VodCat> = emptyList()      // the categories as the provider sent them

    private fun kindReady(kind: String) = Reco.seen(taste().filter { it.kind == kind }).size >= Reco.MIN_TITLES
    /** What the touch Home says under an empty Recommended row. */
    fun homeRecText(kind: String): String = if (!recActive) "Switched off (Settings, or private viewing)" else recEmptyText(kind)
    private fun recEmptyText(kind: String): String {
        if (isPrivate) return "Private viewing is on: nothing is suggested or learned"
        val have = Reco.seen(taste().filter { it.kind == kind }).size
        val what = if (kind == "movie") "films" else "shows"
        return if (have < Reco.MIN_TITLES) "Watch ${Reco.MIN_TITLES - have} more $what to get suggestions ($have of ${Reco.MIN_TITLES} so far)"
        else if (metaJob?.isActive == true) "Learning what you like…"
        else "Nothing new to suggest right now"
    }

    private var metaJob: Job? = null
    /** Looks films up in the background, slowly, for their genre and cast; the list refreshes when done. */
    private fun lookUp(films: List<VodItem>, then: () -> Unit) {
        val todo = films.filter { (it.kind + it.id) !in metaMem && (it.kind + it.id) !in detailCache }.take(40)
        if (todo.isEmpty()) return
        metaJob?.cancel()
        metaJob = viewModelScope.launch {
            for (f in todo) {
                quiet()
                try {
                    if (f.kind == "series") { val l = currentLogin; if (l != null) metaMem[f.kind + f.id] = Reco.metaOf(withContext(Dispatchers.IO) { Vod.seriesDetail(l, f) }) }   // shows have their own look-up
                    else { detailFor(f); metaMem[f.kind + f.id] = Reco.metaOf(detailCache[f.kind + f.id] ?: f) }
                } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) {}
                if ((f.kind + f.id) !in metaMem) metaMem[f.kind + f.id] = Reco.metaOf(f)
                delay(600)
            }
            then()
        }
    }

    private suspend fun recommendRows(kind: String): List<VodItem> {
        val l = currentLogin ?: return emptyList()
        val t = taste()
        // titles watched before the provider was asked: fill in what is known
        for (e in t) if (!e.hasFacets) (metaMem[e.kind + e.id] ?: detailCache[e.kind + e.id]?.let { Reco.metaOf(it) })?.takeIf { it.hasFacets }?.let { d -> e.genre = d.genre; e.cast = d.cast; e.director = d.director; e.year = d.year; e.rating = d.rating; e.country = d.country }
        val started = (if (kind == "movie") contM else contS).map { it.substringBefore('\u001e') }
        val seen = Reco.seen(t) + started.map { kind + it }
        val prof = Reco.profile(t.filter { it.kind == kind })   // films and shows are judged apart
        val pool = ArrayList<VodItem>()
        try {
            withContext(Dispatchers.IO) {
                for (c in Reco.topCats(t, kind)) pool += itemsCached(l, kind, c).take(400)
                // nothing watched in this kind yet: a few of the provider's own categories, never the whole library (too big for a TV box)
                if (pool.isEmpty()) {
                    // (the phone's Home plays titles from search and Home rows, so the group lists may never have been opened: ask for the groups)
                    val groups = vodCats.filter { !it.id.startsWith("*") }.ifEmpty { Vod.categories(l, kind) }
                    for (c in groups.take(3)) pool += itemsCached(l, kind, c.id).take(300)
                }
            }
        } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { return emptyList() } catch (_: OutOfMemoryError) { return emptyList() }
        val missing = Reco.missing(t.filter { it.kind == kind }).map { VodItem(it.id, kind, it.name, "") }
        val again = { if (vodCats.getOrNull(vodCat)?.id == "*rec") selectVodCat(vodCat, now = true); homeRecAt = 0L; if (Th.touch && tTab == "home") loadHomeRec() }
        // nothing known yet about what the watched titles are like: ask the provider for them, and do not rank by rating alone
        if (!Reco.hasTaste(prof)) { lookUp(missing, again); return emptyList() }
        // with IMDb on, "only rated" and the score go by IMDb's rating (what the title list on this device gives; none when it cannot place a title)
        var imdbR: Map<String, Double>? = null
        if (ui("imdb", "off") == "on" && Imdb.have(imdbFile()))
            imdbR = try { withContext(Dispatchers.IO) { imdbRatesOf(pool) } } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { null }
        val rates = imdbR
        val imdbText = { v: VodItem -> rates?.get(v.kind + v.id)?.takeIf { it > 0 }?.let { "%.1f".format(java.util.Locale.US, it) }.orEmpty() }
        val r = if (rates != null) Reco.rank(pool, prof, seen, { metaFor(it).copy(rating = imdbText(it)) }, minRating = ui("recrating", "7").toDoubleOrNull() ?: 0.0, ratingOf = imdbText)
                else Reco.rank(pool, prof, seen, { metaFor(it) }, minRating = ui("recrating", "7").toDoubleOrNull() ?: 0.0)
        lookUp(missing + r.unknown, again)
        return r.rows
    }

    private fun itemsCached(l: Login, kind: String, cat: String?): List<VodItem> {
        val key = "$kind|${cat ?: "*all"}"
        itemCache[key]?.takeIf { System.currentTimeMillis() - it.first < 900_000 }?.let { return it.second }
        return Vod.items(l, kind, cat).also { itemCache[key] = System.currentTimeMillis() to it }
    }

    // ---- sorting movies and shows on the fly (picked as needed, not a setting)
    private val sorts = listOf("added" to "Provider's order", "rating" to "Rating, best first", "year" to "Year, newest first", "name" to "Name, A to Z")
    var vodSort by mutableStateOf("added")
    /** The category's name with how it is sorted, for the heading over the posters. */
    val vodTitle: String get() = vodCats.getOrNull(vodCat)?.name.orEmpty()
    val vodSortLabels: List<String> get() = sorts.map { it.second }
    val vodSortIndex: Int get() = sorts.indexOfFirst { it.first == vodSort }.coerceAtLeast(0)
    /** True while the sort bar above the posters has the remote's focus. */
    var sortFocus by mutableStateOf(false)
    var ctxOpen by mutableStateOf(false)           // the menu button on a title: favourite, full description
    var ctxIdx by mutableIntStateOf(0)
    var detailsOpen by mutableStateOf(false)       // the whole description on one screen
    var detailsDy by mutableIntStateOf(0)
    /** The sort bar shows for movie and show categories, not Continue watching, Recommended or Favourites. */
    val vodSortable: Boolean get() = (section == "movies" || section == "shows") &&
        vodCats.getOrNull(vodCat)?.id.let { it != "*cont" && it != "*rec" && it != "*fav" }
    fun setVodSortIndex(i: Int) {
        if (i !in sorts.indices || sorts[i].first == vodSort) return
        vodSort = sorts[i].first
        if (vodSortable) selectVodCat(vodCat, now = true)
    }
    private suspend fun sortVod(l: List<VodItem>): List<VodItem> =
        if (vodSort == "rating" && ui("imdb", "off") == "on" && Imdb.have(imdbFile())) withContext(Dispatchers.IO) { sortByImdb(l) } else sortPlain(l)
    /** Best IMDb rating first (as the title list on this device gives it); a title it cannot place comes last. */
    private fun sortByImdb(l: List<VodItem>): List<VodItem> {
        val saved = synchronized(imdbQueue) { HashMap(savedMap()) }
        Imdb.Titles(imdbTitlesFile(), imdbFile()).use { t ->
            val key = { v: VodItem -> imdbRateOf(v, t, saved) }
            return if (l is VodView) l.sortedByKey(key) else l.map { it to key(it) }.sortedByDescending { it.second }.map { it.first }
        }
    }
    private val imdbSortCache = java.util.concurrent.ConcurrentHashMap<String, Double>()      // title -> IMDb rating (-1: none), kept for the run
    private fun imdbRateOf(v: VodItem, t: Imdb.Titles, saved: Map<String, String>): Double {
        val k = v.kind + v.id
        imdbSortCache[k]?.let { return it }
        var tt = saved[k]?.takeIf { it != "-" } ?: ""      // what a film page settled, or TMDB said, comes first
        try {
            val (title, ty) = Tmdb.searchTitle(v.name)
            if (tt.isEmpty() && t.usable) tt = t.match(v.kind != "movie", title, v.year.take(4).toIntOrNull() ?: ty, v.rating.toDoubleOrNull() ?: 0.0)
        } catch (_: Exception) {}
        val r = (if (tt.isEmpty()) null else Imdb.rating(imdbFile(), tt))?.takeIf { it > 0 } ?: -1.0
        imdbSortCache[k] = r
        return r
    }
    /** IMDb's rating for each of [l] (by kind and id), for the ones it can place. */
    private fun imdbRatesOf(l: List<VodItem>): Map<String, Double> {
        val saved = synchronized(imdbQueue) { HashMap(savedMap()) }
        val out = HashMap<String, Double>()
        Imdb.Titles(imdbTitlesFile(), imdbFile()).use { t -> for (v in l) imdbRateOf(v, t, saved).takeIf { it > 0 }?.let { out[v.kind + v.id] = it } }
        return out
    }
    private fun sortPlain(l: List<VodItem>): List<VodItem> = if (l is VodView) l.sorted(vodSort) { vodName(it) } else when (vodSort) {
        "rating" -> l.sortedByDescending { it.rating.toDoubleOrNull() ?: -1.0 }
        "year" -> l.sortedByDescending { it.year.toDoubleOrNull() ?: -1.0 }
        "name" -> l.sortedBy { vodName(it.name).lowercase() }
        else -> l
    }
    /** S (or Play/Pause) in Movies and Shows: the next order, applied to the list on screen. */
    fun cycleVodSort() {
        setVodSortIndex((vodSortIndex + 1) % sorts.size)
        toast("Sorted by: " + sorts.first { it.first == vodSort }.second)
    }

    private var vodJob: Job? = null
    private val itemCache = object : LinkedHashMap<String, Pair<Long, List<VodItem>>>(8, 0.75f, true) {
        // only the few lists used last are kept: a provider's lists can be tens of thousands of titles each
        override fun removeEldestEntry(eldest: MutableMap.MutableEntry<String, Pair<Long, List<VodItem>>>?) = size > 3
    }
    private val detailCache = HashMap<String, VodItem>()

    fun vodFavIds(kind: String): Set<String> = (if (kind == "movie") vodFavM else vodFavS).mapNotNull { it.substringBefore('\u001e').ifEmpty { null } }.toSet()

    fun toggleVodFav(i: VodItem) {
        val cur = if (i.kind == "movie") vodFavM else vodFavS
        val next = if (i.id in vodFavIds(i.kind)) cur.filter { it.substringBefore('\u001e') != i.id } else cur + Vod.encode(i)
        if (i.kind == "movie") vodFavM = next else vodFavS = next
        store.setVodFavs(i.kind, next)
        if (vodCats.getOrNull(vodCat)?.id == "*fav") selectVodCat(vodCat, now = true)
    }

    fun openVod(kind: String) {
        if (vodKind == kind && vodCats.isNotEmpty()) return
        val l = currentLogin ?: return
        vodMsg = ""
        if (l.kind != "xtream") { vodMsg = "Movies and shows need an Xtream login"; return }
        vodKind = kind; vodCats = emptyList(); vodBase = emptyList(); vodItems = emptyList(); vodBusy = true
        viewModelScope.launch {
            try {
                val cats = withContext(Dispatchers.IO) { Vod.categories(l, kind) }
                if (vodKind != kind) return@launch
                vodRaw = cats
                if (cats.isEmpty()) vodMsg = "The provider sent no groups. It may have refused the request (460). Check your VPN, and whether another device or app is using the same account."
                // "All movies" loads the provider's whole list at once (tens of thousands of titles): too much for a small box, which has Search for finding anything
                vodBase = listOfNotNull(VodCat("*all", if (kind == "movie") "All movies" else "All shows"), VodCat("*fav", "\u2605 Favourites"), VodCat("*cont", "Continue watching")) + Vod.orderCats(cats, ui("vodgroups", "provider"))
                vodCats = withRec(vodBase)
                // Movies and Shows open on Continue watching; where it is hidden (private viewing), the first of the provider's groups
                val i = vodCats.indexOfFirst { it.id == "*cont" }.let { if (it < 0) vodCats.indexOfFirst { c -> !c.id.startsWith("*") }.let { f -> if (f < 0) 0 else f } else it }
                selectVodCat(i, now = true)
            } catch (e: Exception) { vodMsg = refusedText(e) ?: "Couldn't load: ${e.message ?: e.javaClass.simpleName}"; vodBusy = false; vodKind = "" }
        }
    }

    fun selectVodCat(i: Int, now: Boolean = false) {
        val cat = vodCats.getOrNull(i) ?: return
        val kind = vodKind
        vodCat = i; vodIdx = 0
        if (cat.id != "*all" && cat.id != "*fav") store.setLastVodCat(kind, cat.id)
        else store.setLastVodCat(kind, cat.id)
        vodJob?.cancel()
        vodJob = viewModelScope.launch {
            if (cat.id == "*cont") {
                vodItems = (if (kind == "movie") contM else contS).mapNotNull { Vod.decode(kind, it) }
                vodBusy = false; vodMsg = if (vodItems.isEmpty()) "Nothing to continue. Films and episodes you stop part way through show up here." else ""
                return@launch
            }
            if (cat.id == "*rec") {
                vodItems = emptyList(); vodMsg = ""; vodBusy = true
                val rows = if (recActive && kindReady(kind)) recommendRows(kind) else emptyList()
                if (vodKind == kind && vodCat == i) { vodItems = rows; vodMsg = if (rows.isEmpty()) recEmptyText(kind) else "" }
                vodBusy = false
                return@launch
            }
            if (cat.id == "*fav") {
                vodItems = (if (kind == "movie") vodFavM else vodFavS).mapNotNull { Vod.decode(kind, it) }.reversed()
                vodBusy = false; vodMsg = if (vodItems.isEmpty()) "No favourites yet. Hold OK on a title (or press Menu) to add one." else ""
                return@launch
            }
            if (!now) delay(250)
            val key = "$kind|${cat.id}"
            val hit = itemCache[key]
            if (hit != null && System.currentTimeMillis() - hit.first < 900_000) { vodItems = sortVod(hit.second); vodBusy = false; vodMsg = ""; return@launch }
            val l = currentLogin ?: return@launch
            vodBusy = true; vodMsg = ""
            try {
                // "All" comes from the saved search index (read from a file, or fetched once and kept), not from the provider's whole list each time
                val list = (if (cat.id == "*all") vodIndex(kind)?.takeIf { it.size > 0 }?.let { VodView(it) } else null)
                    ?: withContext(Dispatchers.IO) { Vod.items(l, kind, if (cat.id == "*all") null else cat.id) }
                itemCache[key] = System.currentTimeMillis() to list
                if (vodKind == kind && vodCat == i) { vodItems = sortVod(list); if (list.isEmpty()) vodMsg = "Nothing here" }
            } catch (e: kotlinx.coroutines.CancellationException) { throw e
            } catch (e: Exception) { vodMsg = refusedText(e) ?: "Couldn't load: ${e.message ?: e.javaClass.simpleName}"; vodItems = emptyList() }
            vodBusy = false
        }
    }

    // ---- search over every movie / show (the whole list is fetched once, then kept for three hours)
    private val vodSearchIdx = java.util.concurrent.ConcurrentHashMap<String, VodCompact>()
    private val vodRefreshing = java.util.Collections.newSetFromMap(java.util.concurrent.ConcurrentHashMap<String, Boolean>())
    // one lock for each list, so the movies and the shows are read side by side (a second search for the same list waits for the one in progress)
    private val vodIdxLocks = mapOf("movie" to kotlinx.coroutines.sync.Mutex(), "series" to kotlinx.coroutines.sync.Mutex())
    private val VOD_FRESH = 10_800_000L              // a copy this young is used as it is
    private val VOD_KEEP = 7 * 86_400_000L           // a copy older than this is not used at all
    /** What the copy was made from: another provider or login has its own. */
    private fun vodKey(l: Login, kind: String) = "${l.server.trim().lowercase()}|${l.user}|$kind|1"
    private fun vodFile(l: Login, kind: String) = java.io.File(getApplication<Application>().filesDir, "vodidx-$kind-" + Integer.toHexString(vodKey(l, kind).hashCode()) + ".bin")
    /** The list kept in a file by an earlier read (or null). An older file (one title after another) is packed and saved again in the new form. */
    private fun vodRead(l: Login, kind: String): VodCompact? {
        val f = vodFile(l, kind)
        if (!f.exists()) return null
        try {
            var old = false
            val c = java.io.DataInputStream(java.io.BufferedInputStream(java.io.FileInputStream(f), 64 * 1024)).use { i ->
                val magic = i.readInt()
                if ((magic != 0x564F4431 && magic != 0x564F4432) || i.readUTF() != vodKey(l, kind)) return null
                if (magic == 0x564F4432) return@use VodCompact.readFrom(i, kind)
                old = true
                val at = i.readLong(); val n = i.readInt()
                if (n < 0 || n > 2_000_000) return null
                val b = VodCompact.Builder(kind, n)
                repeat(n) {
                    val id = i.readUTF(); val name = i.readUTF(); val icon = i.readUTF(); val rating = i.readUTF(); val year = i.readUTF(); val ext = i.readUTF()
                    b.add(id, name, icon, rating, year, ext)
                }
                b.build(at)
            }
            if (c == null) { try { f.delete() } catch (_: Throwable) {}; return null }
            if (old) vodWrite(l, c)
            return c
        } catch (e: Throwable) { android.util.Log.w("Armchair", "search: the saved $kind list could not be read (${e.javaClass.simpleName}); reading it again"); try { f.delete() } catch (_: Throwable) {}; return null }
    }
    private fun vodWrite(l: Login, c: VodCompact) {
        val f = vodFile(l, c.kind); val tmp = java.io.File(f.path + ".tmp")
        try {
            java.io.DataOutputStream(java.io.BufferedOutputStream(java.io.FileOutputStream(tmp), 64 * 1024)).use { o ->
                o.writeInt(0x564F4432); o.writeUTF(vodKey(l, c.kind)); c.writeTo(o)
            }
            if (!tmp.renameTo(f)) { f.delete(); tmp.renameTo(f) }
        } catch (e: Throwable) { android.util.Log.w("Armchair", "search: the ${c.kind} list could not be saved: $e"); try { tmp.delete() } catch (_: Throwable) {} }
    }
    /** Reads the whole list from the provider, and keeps it (packed small in memory, and in a file for the next start). */
    private suspend fun vodFetch(l: Login, kind: String): VodCompact {
        val c = download {
            // a background job: the keyboard and the lists come first on a small box
            val tp = Thread.currentThread(); val was = tp.priority
            try {
                tp.priority = Thread.MIN_PRIORITY
                val b = VodCompact.Builder(kind, 0)
                Vod.slim(l, kind, b)
                b.build(System.currentTimeMillis())
            } finally { tp.priority = was }
        }
        vodSearchIdx[vodKey(l, kind)] = c
        withContext(Dispatchers.Main) { itemCache.remove("$kind|*all") }            // (a list on screen from the old copy stays until it is left)
        if (c.size > 0) withContext(Dispatchers.IO) {
            val tp = Thread.currentThread(); val was = tp.priority
            try { tp.priority = Thread.MIN_PRIORITY; vodWrite(l, c) } finally { tp.priority = was }
        }
        return c
    }
    private suspend fun vodIndex(kind: String): VodCompact? = (vodIdxLocks[kind] ?: vodIdxLocks.getValue("movie")).withLock {
        val l = currentLogin?.takeIf { it.kind == "xtream" } ?: return null
        val k = vodKey(l, kind)
        var hit = vodSearchIdx[k]
        if (hit == null) {
            // the copy kept in a file by an earlier read: a second or two, instead of the whole download
            hit = withContext(Dispatchers.IO) { vodRead(l, kind) }?.takeIf { System.currentTimeMillis() - it.at < VOD_KEEP }
            if (hit != null) { vodSearchIdx[k] = hit }
        }
        if (hit != null) {
            // an older copy still answers at once; a fresh one is read behind it
            if (System.currentTimeMillis() - hit.at >= VOD_FRESH && vodRefreshing.add(k))
                viewModelScope.launch { try { vodFetch(l, kind) } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Throwable) {} finally { vodRefreshing.remove(k) } }
            return hit
        }
        vodFetch(l, kind)
    }
    /** Movies ("movie") or shows ("series") whose name holds every word of [q]; names that start with it lead. */
    suspend fun searchVod(kind: String, q: String, limit: Int): List<VodItem> {
        val words = q.lowercase().trim().split(' ').filter { it.isNotEmpty() }
        if (words.isEmpty()) return emptyList()
        val first = q.lowercase().trim()
        return try {
            withContext(Dispatchers.Default) {
                vodIndex(kind)?.search(words, first, limit) ?: emptyList()
            }
        } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Throwable) { emptyList() }
    }
    /** The search screen opened: get both lists ready. */
    fun warmSearch() { for (k in listOf("movie", "series")) viewModelScope.launch {      // (side by side, at the lowest priority so the keyboard comes first)
        try { vodIndex(k) } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Throwable) {} } }

    suspend fun detailFor(i: VodItem): VodItem {
        detailCache[i.kind + i.id]?.let { return it }
        imdbMaybeUpdate(false)
        val l = currentLogin ?: return i
        var d = try { withContext(Dispatchers.IO) { Vod.detail(l, i) } } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (e: Exception) { i }
        val imdbOn = ui("imdb", "off") == "on"
        var foundImdb = ""
        // IMDb's number for this title, found the same way as for the poster: its own title list, then what TMDB said before, then a strict
        // TMDB search (asked once and remembered). No match means no rating.
        var imdbTt = ""
        if (imdbOn) {
            val year = d.year.take(4).toIntOrNull() ?: i.year.take(4).toIntOrNull()      // the film's own info knows the year better than the list does
            imdbTt = try { withContext(Dispatchers.IO) { imdbLocal(i, year) } } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { "" }
            if (imdbTt == "-") imdbTt = ""         // asked before: no match, so no rating
            else if (imdbTt.isEmpty()) tmdbClient("info")?.let { c ->
                imdbTt = try {
                    withContext(Dispatchers.IO) {
                        val k = i.kind + i.id
                        val t = c.imdbId(if (i.kind == "movie") "movie" else "tv", i.name, year, i.rating.toDoubleOrNull() ?: 0.0)
                        synchronized(imdbQueue) { savedMap()[k] = t.ifEmpty { "-" }; Imdb.appendSaved(imdbSavedFile(), k, t) }
                        t
                    }
                } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (e: Exception) { tmdbProblem(e); "" }
            }
        }
        tmdbClient("info")?.let { c ->
            d = try {
                withContext(Dispatchers.IO) { Tmdb.mergeDetail(d, c.forTitle(if (i.kind == "movie") "movie" else "tv", i.name, d.year.take(4).toIntOrNull()), ui("tmdbmode", "fill")) }
            } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (e: Exception) { tmdbProblem(e); d }
        }
        if (imdbOn) {      // only IMDb's rating is shown: what was found, or nothing
            val r = if (imdbTt.isEmpty()) null else withContext(Dispatchers.IO) { Imdb.rating(imdbFile(), imdbTt) }
            if (r != null && r > 0) foundImdb = "%.1f".format(java.util.Locale.US, r)
            imdbRatings[i.kind + i.id] = foundImdb      // the page knows more than the poster (the year, above all): the poster shows what the page found
            d = d.copy(rating = foundImdb)
            if (imdbTt.isNotEmpty()) {      // what the page settled is kept: the lists use it from now on
                val k = i.kind + i.id
                withContext(Dispatchers.IO) { synchronized(imdbQueue) { if (savedMap()[k] != imdbTt) { savedMap()[k] = imdbTt; Imdb.appendSaved(imdbSavedFile(), k, imdbTt) } } }
            }
            // sorted by IMDb's rating: a title the page re-rated goes to where it now belongs
            val newR = foundImdb.toDoubleOrNull() ?: -1.0
            val oldR = imdbSortCache.put(i.kind + i.id, newR)
            val catId = vodCats.getOrNull(vodCat)?.id
            if (oldR != newR && vodSort == "rating" && catId != "*rec" && catId != "*fav" && catId != "*cont" && vodItems.any { it.kind == i.kind && it.id == i.id }) {
                val again = withContext(Dispatchers.IO) { sortByImdb(vodItems) }
                vodItems = again
            }
        }
        detailCache[i.kind + i.id] = d
        return d
    }

    // -- IMDb ratings (Imdb.kt): IMDb's free ratings and title lists, downloaded by the app and kept small on disk -----------
    /** IMDb's rating for each poster looked up this run ("" when it has none). */
    val imdbRatings = mutableStateMapOf<String, String>()
    /** Counts the times what was looked up was thrown away, so the posters ask again. */
    var imdbRev by mutableIntStateOf(0)
        private set
    private val imdbAsked = HashSet<String>()
    private val imdbQueue = java.util.ArrayDeque<VodItem>()      // to be matched in the title list (quick); also the lock for the three below
    private val imdbSlow = java.util.ArrayDeque<VodItem>()       // the list could not place these: TMDB is asked (slow), after the quick ones
    private var imdbSaved: HashMap<String, String>? = null       // what TMDB answered before ("tt..." or "-"), loaded from disk when first needed
    private var imdbJob: Job? = null
    private fun savedMap(): HashMap<String, String> = imdbSaved ?: Imdb.loadSaved(imdbSavedFile()).also { imdbSaved = it }     // (call under the lock)
    private fun imdbReset() {
        imdbAsked.clear(); synchronized(imdbQueue) { imdbQueue.clear(); imdbSlow.clear(); imdbSaved = null }; imdbSortCache.clear(); imdbRatings.clear(); imdbRev++
    }
    /** The rating a poster shows: the provider's, or with IMDb on only IMDb's (nothing until found, and when there is none). */
    fun rated(v: VodItem): String { if (ui("imdb", "off") != "on") return v.rating; return imdbRatings[v.kind + v.id].orEmpty() }
    /** A poster came into view: look its IMDb rating up in the background (newest first; each answer is kept for the run). */
    fun wantImdb(v: VodItem) {
        if (ui("imdb", "off") != "on" || imdbBusy) return                 // (while the lists are coming, the posters wait)
        val k = v.kind + v.id
        if (k in imdbRatings || !imdbAsked.add(k)) return
        if (!Imdb.have(imdbFile())) { imdbAsked.remove(k); return }      // the file is still coming
        synchronized(imdbQueue) {
            imdbQueue.addLast(v)
            while (imdbQueue.size > 400) imdbQueue.pollFirst()?.let { imdbAsked.remove(it.kind + it.id) }       // scrolled away long ago: asked again if it comes back
        }
        imdbKick(tmdbClient("info"))       // (may be none: the title list does most of the work, TMDB only places what it could not)
    }
    /** IMDb's number for [v] from the title list on this device, else from what TMDB said before; "" when neither knows (or TMDB said there is none). */
    private fun imdbLocal(v: VodItem, year: Int?): String {
        val s = synchronized(imdbQueue) { savedMap()[v.kind + v.id] }
        if (s != null && s != "-") return s      // what a film page settled, or TMDB said, comes first
        val (title, ty) = Tmdb.searchTitle(v.name)
        Imdb.Titles(imdbTitlesFile(), imdbFile()).use { t ->
            if (t.usable) { val tt = t.match(v.kind != "movie", title, year ?: ty, v.rating.toDoubleOrNull() ?: 0.0); if (tt.isNotEmpty()) return tt }
        }
        return s ?: ""        // "-" when TMDB was asked before and could not tell either
    }
    private fun imdbKick(c: Tmdb.Client?) {
        if (imdbJob != null) return
        val file = imdbFile()
        imdbJob = viewModelScope.launch {
            withContext(Dispatchers.IO) {
                Imdb.Titles(imdbTitlesFile(), file).use { titles ->
                    while (true) {
                        var slow = false
                        val v = synchronized(imdbQueue) { imdbQueue.pollLast() ?: (if (c != null) imdbSlow.pollLast()?.also { slow = true } else null) } ?: break
                        val k = v.kind + v.id
                        try {
                            val year = v.year.take(4).toIntOrNull()
                            val pr = v.rating.toDoubleOrNull() ?: 0.0
                            var tt = ""
                            var later = false
                            val dropped = ArrayList<String>()
                            if (!slow) {
                                val (title, ty) = Tmdb.searchTitle(v.name)
                                if (titles.usable) tt = titles.match(v.kind != "movie", title, year ?: ty, pr)
                                if (tt.isEmpty()) {
                                    var saved: String? = null; var queued = false
                                    synchronized(imdbQueue) {
                                        saved = savedMap()[k]
                                        if (saved == null && c != null) {
                                            imdbSlow.addLast(v); queued = true
                                            while (imdbSlow.size > 80) imdbSlow.pollFirst()?.let { dropped.add(it.kind + it.id) }
                                        }
                                    }
                                    val sv = saved
                                    if (sv != null) { if (sv != "-") tt = sv }                    // asked of TMDB before
                                    else if (queued) later = true
                                }
                            } else {
                                tt = c!!.imdbId(if (v.kind == "movie") "movie" else "tv", v.name, year, pr)
                                synchronized(imdbQueue) { savedMap()[k] = tt.ifEmpty { "-" }; Imdb.appendSaved(imdbSavedFile(), k, tt) }
                            }
                            if (dropped.isNotEmpty()) withContext(Dispatchers.Main) { imdbAsked.removeAll(dropped.toSet()) }
                            if (later) continue                       // not known yet: the poster stays as it is until TMDB has been asked
                            val r = if (tt.isEmpty()) null else Imdb.rating(file, tt)
                            val text = if (r != null && r > 0) "%.1f".format(java.util.Locale.US, r) else ""
                            withContext(Dispatchers.Main) { imdbRatings[k] = text }
                        } catch (e: kotlinx.coroutines.CancellationException) { throw e }
                        catch (e: Exception) {            // TMDB is not answering: ask again later, not now
                            withContext(Dispatchers.Main) { imdbAsked.clear(); tmdbProblem(e) }
                            synchronized(imdbQueue) { imdbQueue.clear(); imdbSlow.clear() }
                            break
                        }
                    }
                }
            }
            imdbJob = null
            if (synchronized(imdbQueue) { imdbQueue.isNotEmpty() || (c != null && imdbSlow.isNotEmpty()) }) imdbKick(c)         // something came in while it was finishing
        }
    }
    var imdbNote by mutableStateOf("")
    private var imdbBusy = false
    private var imdbTried = false
    fun imdbFile() = java.io.File(getApplication<Application>().filesDir, "imdb_ratings.bin")
    fun imdbTitlesFile() = java.io.File(getApplication<Application>().filesDir, "imdb_titles.bin")
    fun imdbSavedFile() = java.io.File(getApplication<Application>().filesDir, "imdb_found.tsv")
    fun imdbStatus(): String {
        if (imdbNote.isNotEmpty()) return imdbNote
        val f = imdbFile()
        if (!Imdb.have(f)) return "Not downloaded yet. Enter downloads it"
        val days = ((System.currentTimeMillis() - f.lastModified()) / 86_400_000L).toInt()
        val names = if (Imdb.haveTitles(imdbTitlesFile())) ", ${Imdb.countTitles(imdbTitlesFile())} names" else ", no title list yet"
        return "${Imdb.count(f)} ratings$names, " + if (days <= 0) "updated today" else "updated $days days ago"
    }
    /** On: get the files when they are not here, and renew them when a month old (once a run); [force] downloads them now. */
    fun imdbMaybeUpdate(force: Boolean) {
        if (ui("imdb", "off") != "on" && !force || imdbBusy) return
        val f = imdbFile(); val tf = imdbTitlesFile()
        if (!force) {
            if (imdbTried) return
            if (Imdb.have(f) && Imdb.haveTitles(tf) && System.currentTimeMillis() - f.lastModified() < Imdb.STALE_MS) return
            imdbTried = true
        }
        imdbBusy = true; imdbNote = "Downloading the ratings..."
        viewModelScope.launch {
            var saved = false      // the ratings are in place, whatever happens to the title list
            val err = withContext(Dispatchers.IO) {
                try {
                    val built = Http.client.newCall(okhttp3.Request.Builder().url(Imdb.URL).header("User-Agent", "ArmchairIPTV").build()).execute().use { r ->
                        if (!r.isSuccessful) Imdb.Built("IMDb answered ${r.code}", LongArray(0)) else Imdb.build(r.body!!.byteStream(), f)
                    }
                    if (built.error.isNotEmpty()) built.error
                    else {
                        saved = true
                        synchronized(imdbQueue) { Imdb.forgetMisses(imdbSavedFile()); imdbSaved = null }      // a new list may place what TMDB could not
                        imdbNote = "Loading IMDb names... 0%"
                        // the title list is big (every title IMDb has): read as it arrives; only films and shows with a rating are kept
                        Http.client.newCall(okhttp3.Request.Builder().url(Imdb.TITLES_URL).header("User-Agent", "ArmchairIPTV").build()).execute().use { r ->
                            if (!r.isSuccessful) "the ratings are in, but IMDb's title list answered ${r.code}"
                            else {
                                val body = r.body!!
                                val x = Imdb.buildTitles(Imdb.Counting(body.byteStream(), body.contentLength()) { imdbNote = it }, built.votes, tf)
                                if (x.isEmpty()) "" else "the ratings are in, but $x"
                            }
                        }
                    }
                } catch (e: Exception) { "Can't download the IMDb lists: ${e.message}" }
            }
            imdbBusy = false; imdbNote = err; detailCache.clear(); if (saved) imdbReset()
        }
    }

    // -- TMDB: what the provider leaves out -------------------------------------------------
    private var tmdbObj: Tmdb.Client? = null
    private var tmdbWarned = false
    var tmdbNote by mutableStateOf("")

    fun tmdbKey(): String = ui("tmdbkey", "").trim()
    /** True when TMDB is on, has a key, and is on for [part] ("eps" or "info"). */
    fun tmdbOn(part: String = ""): Boolean = ui("tmdb", "off") == "on" && tmdbKey().isNotEmpty() && (part.isEmpty() || ui("tmdb$part", "on") == "on")
    fun tmdbClient(part: String = ""): Tmdb.Client? {
        if (!tmdbOn(part)) return null
        val key = tmdbKey(); val lang = ui("tmdblang", "en-GB")
        tmdbObj?.takeIf { it.key == key && it.lang == lang }?.let { return it }
        return Tmdb.Client(key, lang, java.io.File(getApplication<Application>().cacheDir, "tmdb")).also { tmdbObj = it }
    }
    /** TMDB trouble never stops a screen showing what the provider sent: tell the person once. */
    private fun tmdbProblem(e: Exception) {
        if (!tmdbWarned) { tmdbWarned = true; viewModelScope.launch { toast(e.message ?: "TMDB didn't answer") } }
    }
    /** A TMDB setting changed: what was filled in no longer holds. */
    fun tmdbChanged() { tmdbObj = null; tmdbWarned = false; tmdbNote = ""; detailCache.clear() }
    fun checkTmdb() {
        val key = tmdbKey()
        if (key.isEmpty()) { tmdbNote = "Enter a key first"; return }
        tmdbNote = "Checking..."
        val lang = ui("tmdblang", "en-GB")
        viewModelScope.launch { tmdbNote = withContext(Dispatchers.IO) { Tmdb.Client(key, lang, null).check().ifEmpty { "The key works" } } }
    }
    private fun withTmdbEpisodes(show: VodItem, eps: List<Episode>): List<Episode> {
        val c = tmdbClient("eps") ?: return eps
        if (eps.isEmpty()) return eps
        return try {
            val got = c.forEpisodes(show.name, show.year.take(4).toIntOrNull(), eps.map { it.season }.distinct().sorted())
            Tmdb.mergeEpisodes(eps, got, ui("tmdbmode", "fill"))
        } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (e: Exception) { tmdbProblem(e); eps }
    }

    fun playVod(i: VodItem, fromStart: Boolean = false) {
        val l = currentLogin ?: return
        startOver = fromStart
        playingItem = i; playingEpId = null; playPrivate = isPrivate
        playChannel(Channel(id = "vod:${i.id}", name = i.name, group = "Movies", logo = i.icon.ifBlank { null }, url = Vod.movieUrl(l, i.id, i.ext), epgId = null, vod = true))
    }

    fun openEpisodes(show: VodItem) {
        val l = currentLogin ?: return
        episodesFor = show; episodes = emptyList(); epsBusy = true; epsMsg = ""
        viewModelScope.launch {
            try { episodes = withContext(Dispatchers.IO) { withTmdbEpisodes(show, Vod.episodes(l, show.id)) } } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (e: Exception) { episodes = emptyList(); epsMsg = refusedText(e) ?: "Couldn't load the episodes: ${e.message ?: e.javaClass.simpleName}" }
            epsBusy = false
        }
    }

    fun playEpisode(show: VodItem, e: Episode, fromStart: Boolean = false) {
        val l = currentLogin ?: return
        startOver = fromStart
        val tag = "S%02dE%02d".format(e.season, e.num)
        playingItem = show; playingEpId = e.id; playPrivate = isPrivate
        playChannel(Channel(id = "vod:${e.id}", name = "${show.name}  $tag  ${e.title}", group = "Shows", logo = show.icon.ifBlank { null }, url = Vod.episodeUrl(l, e.id, e.ext), epgId = null, vod = true))
    }

    // ---- the touch home screen: what the provider added lately
    var homeNew by mutableStateOf<Map<String, List<VodItem>>>(emptyMap())
    var homeBusy by mutableStateOf(false)
    private var homeFor = ""
    /** The newest films and shows (by the provider's own "added" time). What was found last time shows at once; the lists are then read again in the
     *  background (both together, as a stream, keeping only the newest few) and the page updates. Quietly gives up when it can't. */
    fun loadHome() {
        val l = currentLogin ?: return
        if (homeBusy || l.kind != "xtream") return
        val pid = activeId ?: ""
        if (homeFor != pid) {              // another playlist: its own last answer
            homeFor = pid
            homeNew = mapOf("movie" to decodeHome("movie", pid), "series" to decodeHome("series", pid))
        }
        if (System.currentTimeMillis() - homeAt < 600_000 && homeNew.values.any { it.isNotEmpty() }) return      // asked within the last ten minutes
        homeBusy = true
        viewModelScope.launch {
            try {
                val r = withContext(Dispatchers.IO) {
                    listOf("movie", "series").map { k -> async { k to try { Vod.newest(l, k, 24) } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) { emptyList<VodItem>() } } }
                        .map { it.await() }.toMap()
                }
                val merged = r.mapValues { (k, v) -> v.ifEmpty { homeNew[k].orEmpty() } }
                homeNew = merged; homeAt = System.currentTimeMillis()
                for ((k, v) in merged) store.setPref("homenew_${k}_$pid", v.joinToString("\u001f") { Vod.encode(it) })
            } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) {} catch (_: OutOfMemoryError) {}
            homeBusy = false
        }
    }
    private var homeAt = 0L

    /** Recommended films and shows for the touch home screen (empty until enough has been watched, and in private viewing). */
    var homeRec by mutableStateOf<Map<String, List<VodItem>>>(emptyMap())
    private var homeRecAt = 0L
    private var homeRecJob: Job? = null
    fun loadHomeRec() {
        if (!recActive) { homeRec = emptyMap(); return }
        if (currentLogin == null) return
        if (System.currentTimeMillis() - homeRecAt < 180_000 && homeRec.values.any { it.isNotEmpty() }) return
        if (homeRecJob?.isActive == true) return
        homeRecJob = viewModelScope.launch {
            try {
                val out = HashMap<String, List<VodItem>>()
                for (k in listOf("movie", "series")) out[k] = if (kindReady(k)) recommendRows(k).take(24) else emptyList()
                homeRec = out; homeRecAt = System.currentTimeMillis()
            } catch (e: kotlinx.coroutines.CancellationException) { throw e } catch (_: Exception) {} catch (_: OutOfMemoryError) {}
        }
    }
    private fun decodeHome(kind: String, pid: String): List<VodItem> =
        store.pref("homenew_${kind}_$pid", "").split('\u001f').filter { it.isNotEmpty() }.mapNotNull { Vod.decode(kind, it) }
    /** The channels watched lately, for Continue watching on the touch Home (none in private viewing). */
    fun homeChannels(): List<Channel> = if (isPrivate) emptyList() else channelsFor(G_RECENT, "").filter { !it.vod }.take(12)
    /** Films and shows left part-way, newest first (empty in private viewing). */
    fun homeContinue(): List<VodItem> =
        if (isPrivate) emptyList() else (contM.mapNotNull { Vod.decode("movie", it) } + contS.mapNotNull { Vod.decode("series", it) }).take(20)

    // ---- the film page, the question when something was left part-way, and trailers
    /** The film whose information page is open. */
    var infoItem by mutableStateOf<VodItem?>(null)
    /** Why a trailer could not be opened, shown in red on the page. */
    var trailerError by mutableStateOf("")
    /** Set by [playVod] / [playEpisode] when the viewer chose to play from the beginning; read once by the player. */
    var startOver = false

    /** The question "Continue from 12:34 / Play from the beginning". */
    class ResumeAsk(val title: String, val pos: Long, val play: (Boolean) -> Unit)
    var resumeAsk by mutableStateOf<ResumeAsk?>(null)
    var resumeIdx by mutableIntStateOf(0)

    /** Enter on a film: its information page, or (Settings > Movies and Shows) straight to playing. */
    fun openMovie(i: VodItem) { if (ui("movieinfo", "on") == "on") { trailerError = ""; infoItem = i } else playMovie(i) }
    fun playMovie(i: VodItem) = askResume("vod:${i.id}", vodName(i.name)) { fresh -> playVod(i, fresh) }
    fun playEpisodeAsk(show: VodItem, e: Episode) = askResume("vod:${e.id}", episodeTitle(show, e).ifEmpty { "Episode ${e.num}" }) { fresh -> playEpisode(show, e, fresh) }
    private fun askResume(id: String, title: String, play: (Boolean) -> Unit) {
        val pg = progress(id)
        if (pg != null && pg.first >= 35_000) { resumeIdx = 0; resumeAsk = ResumeAsk(title, pg.first, play) } else play(false)
    }

    /** An episode's title as shown: your removed words gone, and the show's name and "S01E01 -" that many providers put in front dropped.
     *  Empty when only a number is left (the screens say "Episode 3" themselves). Playing keeps the provider's own title. */
    fun episodeTitle(show: VodItem, e: Episode): String {
        val series = vodName(show.name)
        var t = vodName(e.title)
        if (series.isNotEmpty() && t.startsWith(series, ignoreCase = true)) t = t.drop(series.length).trimStart(' ', '-', '\u2013', ':')
        val t2 = t.replace(Regex("^.*?\\bS\\d{1,3}\\s*E\\d{1,4}\\b\\s*[-\u2013:]*\\s*", RegexOption.IGNORE_CASE), "")
        if (t2.isNotBlank()) t = t2
        t = t.trim()
        if (Regex("S\\d{1,3}\\s*E\\d{1,4}", RegexOption.IGNORE_CASE).matches(t) || t.equals("episode ${e.num}", ignoreCase = true)) t = ""
        return t
    }

    /** The trailer to offer for a film or show ("" for none): the provider's own, else (Settings > Movies and Shows > Trailers) a YouTube search. */
    fun trailerFor(name: String, year: String, provider: String): String {
        val mode = ui("trailers", "on")
        if (mode == "off") return ""
        if (provider.isNotBlank()) return provider
        if (mode != "on") return ""
        val n = vodName(name).replace(Regex("\\s*\\([^)]*\\)"), "").trim()
        if (n.isEmpty()) return ""
        val q = listOf(n, year.take(4), "official trailer").filter { it.isNotBlank() }.joinToString(" ")
        return "https://www.youtube.com/results?search_query=" + java.net.URLEncoder.encode(q, "UTF-8")
    }

    /** Opens a trailer in the YouTube app (or whatever on this device opens YouTube). Says why on the page when nothing can. */
    fun openTrailer(url: String) {
        trailerError = ""
        if (url.isBlank()) return
        try {
            val ctx = getApplication<Application>()
            ctx.startActivity(android.content.Intent(android.content.Intent.ACTION_VIEW, android.net.Uri.parse(url)).addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK))
        } catch (e: android.content.ActivityNotFoundException) {
            trailerError = "No app on this device can play YouTube trailers. Install the YouTube app."
        } catch (e: Exception) {
            trailerError = "The trailer could not be opened (${e.message ?: e.javaClass.simpleName})."
        }
    }

    private fun playChannel(c: Channel) { zapList = emptyList(); playing = c }

    // ---- playback

    /** Play [c]; channel up/down then moves within [list]. */
    /** Last channel (the L key) and typing a channel number. */
    var lastCh: Channel? = null
    var prevCh: Channel? = null
    fun noted(c: Channel) { if (!c.vod && lastCh?.id != c.id) { prevCh = lastCh; lastCh = c } }
    fun playLast(): Boolean {
        val p = prevCh ?: channels.firstOrNull { it.key == store.lastChannel && it.id != playing?.id } ?: return false
        playFrom(p, zapList.ifEmpty { channels }); return true
    }
    fun playNumber(n: Int): Boolean {
        val l = zapList.ifEmpty { channels }
        val c = l.firstOrNull { it.num == n } ?: return false
        playFrom(c, l); return true
    }
    fun playFrom(c: Channel, list: List<Channel>) {
        everPlayed = true
        zapList = list
        playing = c
        playPrivate = isPrivate
        if (isPrivate) return
        store.lastChannel = c.key
        if (uiInt("histdelay", 5) == 0) addRecent(c)
    }

    val isPrivate: Boolean get() = ui("private", "off") == "on"
    /** Called once a channel has played for the chosen time, so channels only passed through aren't counted. */
    fun addRecent(c: Channel) {
        if (isPrivate || playPrivate) return
        recents = (listOf(c.key) + recents.filter { it != c.key }).take(40)
        recentAt = recentAt + (c.key to System.currentTimeMillis())
        store.setRecents(recents); store.setRecentTimes(recentAt)
    }

    fun playCatchup(c: Channel, list: List<Channel>, at: Long) { playAt = at; playFrom(c, list) }

    fun zap(step: Int) {
        val cur = playing ?: return
        if (cur.vod) return
        val list = zapList.ifEmpty { channels.filter { it.group == cur.group } }
        val i = list.indexOfFirst { it.id == cur.id }
        if (i < 0 || list.isEmpty()) return
        playFrom(list[(i + step + list.size) % list.size], list)
    }

    // Last, so every property above exists before a playlist is opened.
    init { startup(); viewModelScope.launch { delay(8000); checkForUpdate(false) } }
}
