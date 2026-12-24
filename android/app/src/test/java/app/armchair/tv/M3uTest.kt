package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class M3uTest {
    private fun entry(name: String, url: String) = "#EXTINF:-1 group-title=\"News\",$name\n$url\n"
    private val a = entry("A", "http://x/a"); private val b = entry("B", "http://x/b"); private val c = entry("C", "http://x/c")
    private fun parse(text: String) = M3u.parse(text.reader().buffered().lineSequence())
    private fun ids(text: String) = parse("#EXTM3U\n$text").channels.associate { it.name to it.id }

    @Test fun aChannelAddedOnTopLeavesTheOtherIdsAlone() {
        val before = ids(a + b); val after = ids(c + a + b)
        assertEquals(before["A"], after["A"]); assertEquals(before["B"], after["B"])
        assertEquals(3, after.values.toSet().size)
    }

    @Test fun oneAddressListedTwiceGivesTwoIds() {
        val l = parse(entry("A", "http://x/a") + entry("A2", "http://x/a") + entry("A3", "http://x/a#2") + entry("A4", "http://x/a")).channels.map { it.id }
        assertEquals(4, l.toSet().size)
        assertEquals("http://x/a", l[0])
    }

    @Test fun readsTheUsualFields() {
        val p = parse("#EXTM3U x-tvg-url=\"http://g/1.xml, http://g/2.xml\"\r\n" +
            "#EXTINF:-1 tvg-id=\"one.uk\" TVG-LOGO=\"http://l/1.png\" tvg-chno=\"7\" group-title=\"UK, News\",BBC, One\r\n#EXTVLCOPT:x=y\r\n\r\n  http://x/1  \r\n" +
            "http://x/stray\n#EXTINF:-1 tvg-name=\"Two\",\nhttp://x/2")
        assertEquals("http://g/1.xml", p.epgUrl)
        assertEquals(listOf("One", "Two"), p.channels.map { it.name })
        assertEquals(listOf("http://x/1", "http://x/2"), p.channels.map { it.url })
        assertEquals(listOf(7, 2), p.channels.map { it.num })
        assertEquals(listOf("UK, News", "Other"), p.channels.map { it.group })
        assertEquals("one.uk", p.channels[0].epgId); assertEquals("http://l/1.png", p.channels[0].logo); assertNull(p.channels[1].epgId)
    }
}
