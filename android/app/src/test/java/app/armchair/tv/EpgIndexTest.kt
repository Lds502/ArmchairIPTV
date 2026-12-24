package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Test

class EpgIndexTest {
    private val g = EpgIndex(mapOf("one" to listOf(Programme(0, 10, "First", "")), "two" to listOf(Programme(0, 10, "Second", ""))), mapOf("channeltwo" to "two"))
    private fun ch(name: String, epg: String?) = Channel("7", name, "g", null, "u", epg)

    @Test fun aChannelThatChangedUnderTheSameIdGetsItsOwnGuide() {
        assertEquals("First", g.now(ch("Channel One", "one"), 5)?.title)
        assertEquals("Second", g.now(ch("Channel One", "TWO "), 5)?.title)
        assertEquals("Second", g.now(ch("Channel Two", null), 5)?.title)
    }
}
