package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Test
import org.xmlpull.v1.XmlPullParser

class XmltvParseTest {
    private class Ev(val type: Int, val name: String?, val text: String = "", val attrs: Map<String, String> = emptyMap())

    /** A pull parser over a fixed list of events, which notes every text it is asked for. */
    private class Events(private val evs: List<Ev>, val read: MutableList<String> = ArrayList()) {
        private var i = 0
        val parser = java.lang.reflect.Proxy.newProxyInstance(javaClass.classLoader, arrayOf(XmlPullParser::class.java)) { _, m, a ->
            when (m.name) {
                "getEventType" -> evs[i].type
                "next" -> evs[++i].type
                "getName" -> evs[i].name
                "getAttributeValue" -> evs[i].attrs[a[1]]
                "nextText" -> { val t = evs[i].text; read += t; i++; t }
                else -> error(m.name)
            }
        } as XmlPullParser
    }
    private fun leaf(name: String, text: String) = listOf(Ev(XmlPullParser.START_TAG, name, text), Ev(XmlPullParser.END_TAG, name))
    private fun chan(id: String, name: String) = listOf(Ev(XmlPullParser.START_TAG, "channel", attrs = mapOf("id" to id))) + leaf("display-name", name) + Ev(XmlPullParser.END_TAG, "channel")
    private fun prog(ch: String, start: String, stop: String, title: String) =
        listOf(Ev(XmlPullParser.START_TAG, "programme", attrs = mapOf("channel" to ch, "start" to start, "stop" to stop))) +
            leaf("title", title) + leaf("desc", "$title text") + Ev(XmlPullParser.END_TAG, "programme")
    private fun ch(id: String, name: String, epg: String?) = Channel(id, name, "g", null, "http://x/$id", epg)

    @Test fun readsTextsOnlyOfWhatItKeeps() {
        val one = ch("1", "One", "one.uk"); val two = ch("2", "Two HD", null)
        val evs = Events(listOf(Ev(XmlPullParser.START_DOCUMENT, null)) + chan("two.uk", "Two HD") + chan("other.uk", "Other") +
            prog("One.UK", "20250101100000 +0000", "20250101110000 +0000", "A") +
            prog("other.uk", "20250101100000 +0000", "20250101110000 +0000", "B") +
            prog("one.uk", "20250109100000 +0000", "20250109110000 +0000", "C") +
            prog("one.uk", "bad", "20250101110000 +0000", "D") +
            prog("two.uk", "20250101110000 +0000", "20250101120000 +0000", "E") +
            Ev(XmlPullParser.END_DOCUMENT, null))
        val from = Xmltv.time("20250101000000 +0000")!!
        val g = Xmltv.parse(evs.parser, listOf(one, two), from, from + 86_400_000L)
        assertEquals(listOf("A"), g.list(one).map { it.title })
        assertEquals(listOf("E text"), g.list(two).map { it.desc })
        assertEquals(2, g.channelCount)
        assertEquals(listOf("Two HD", "Other", "A", "A text", "E", "E text"), evs.read)
    }
}
