package app.armchair.tv

data class Channel(
    val id: String,
    val name: String,
    val group: String,
    val logo: String?,
    val url: String,
    val epgId: String?,
    val streamId: String? = null,
    /** Days of catch-up the provider keeps for this channel (0 = none). */
    val archiveDays: Int = 0,
    /** Channel number from the provider (0 = none). */
    val num: Int = 0,
    /** A film or episode: plays once, seekable, no guide. */
    val vod: Boolean = false,
    /** The provider's own name when [name] has been tidied, so favourites keep matching. */
    val rawName: String? = null,
) {
    /** Stable across reloads, for favourites and history. */
    val key: String get() = streamId ?: "${rawName ?: name}|$group"
}

/** Channels plus the guide address the provider advertises (may be null). */
data class Playlist(val channels: List<Channel>, val epgUrl: String?)

/** Times are epoch milliseconds. */
data class Programme(val start: Long, val stop: Long, val title: String, val desc: String)
