package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Test

class XtreamRowTest {
    private val cats = mapOf("5" to "UK")
    private fun row(vararg f: Pair<String, String>) = Xtream.channel(mapOf(*f), cats, "http://h/live/u/p")

    @Test fun aFullRow() = assertEquals(
        Channel("12", "BBC One", "UK", "http://l/1.png", "http://h/live/u/p/12.m3u8", "one.uk", "12", archiveDays = 7, num = 4),
        row("stream_id" to "12", "name" to "BBC One", "category_id" to "5", "stream_icon" to "http://l/1.png", "epg_channel_id" to "one.uk",
            "num" to "4", "tv_archive" to "1", "tv_archive_duration" to "7"))

    @Test fun missingAndEmptyFields() {
        assertEquals(Channel("1", "", "Other", null, "http://h/live/u/p/1.m3u8", null, "1"), row("stream_id" to "1", "stream_icon" to "", "epg_channel_id" to " ", "num" to "", "tv_archive" to "0", "tv_archive_duration" to "7"))
        assertEquals(3, row("stream_id" to "1", "tv_archive" to "1", "tv_archive_duration" to "").archiveDays)
        assertEquals(4, row("stream_id" to "1", "num" to "4.0").num)
    }
}
