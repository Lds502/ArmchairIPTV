package app.armchair.tv

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Test
import java.util.GregorianCalendar
import java.util.Random
import java.util.TimeZone

class XmltvTimeTest {
    private val zone = TimeZone.getDefault()
    @After fun putZoneBack() = TimeZone.setDefault(zone)

    private val tre = Regex("""(\d{4})(\d{2})(\d{2})(\d{2})(\d{2})(\d{2})?\s*(Z|[+-]\d{4})?""", RegexOption.IGNORE_CASE)

    /** The reference: every date through the pattern and the calendar. */
    private fun reference(s: String?): Long? {
        val g = (tre.find(s?.trim() ?: return null) ?: return null).groupValues
        val off = g[7]
        val cal = GregorianCalendar(if (off.isEmpty()) TimeZone.getDefault() else TimeZone.getTimeZone("UTC"))
        cal.clear()
        cal.set(g[1].toInt(), g[2].toInt() - 1, g[3].toInt(), g[4].toInt(), g[5].toInt(), g[6].ifEmpty { "0" }.toInt())
        var ms = cal.timeInMillis
        if (off.length == 5) ms -= (if (off[0] == '-') -1 else 1) * (off.substring(1, 3).toInt() * 60 + off.substring(3, 5).toInt()) * 60_000L
        return ms
    }
    private fun same(s: String?) = assertEquals("\"$s\"", reference(s), Xmltv.time(s))

    @Test fun knownInstants() {
        assertEquals(1_735_689_600_000L, Xmltv.time("20250101000000 +0000"))
        assertEquals(1_735_689_600_000L, Xmltv.time("20250101013000 +0130"))
        assertEquals(1_709_164_800_000L, Xmltv.time("20240229000000Z"))
    }

    @Test fun everyDayOverFourCenturies() {
        for (y in 1590..2110) for (m in 1..12) for (d in intArrayOf(1, 15, 28, 29, 30, 31)) same("%04d%02d%02d123456 +0000".format(y, m, d))
    }

    @Test fun oddSpellings() {
        val zones = listOf("UTC", "Europe/London", "America/New_York", "Asia/Kolkata")
        val list = listOf(null, "", " ", "abc", "2025", "202501010000", "2025010100000", "20250101000000", "202501010000 +0100", "20250101000000+0100",
            "20250101000000   -0530", "20250101000000\t+0100", "20250101000000 z", "20250101000000 UTC", "20250101000000 +01", "20250101000000 +01:00",
            "20250101000000 +01000", "202501010000001 +0100", "x20250101000000 +0100", "20250101000000 +0100 x", "20250101000000 + 0100", "20251301000000 +0000",
            "20250001000000 +0000", "20250100000000 +0000", "20250199996199 +9999", "00010101000000 +0000", "15821010000000 +0000", "20250330013000", "20251026013000", "\u00a020250101000000 +0000")
        for (z in zones) { TimeZone.setDefault(TimeZone.getTimeZone(z)); list.forEach { same(it) } }
    }

    @Test fun randomText() {
        val r = Random(7)
        repeat(200_000) {
            val digits = (0 until 10 + r.nextInt(7)).map { i -> if (i == 0) '2' else if (i == 1) '0' else '0' + r.nextInt(if (i == 4 || i == 6 || i == 8) 3 else 10) }.joinToString("")
            val gap = " ".repeat(r.nextInt(3))
            val tail = when (r.nextInt(5)) { 0 -> ""; 1 -> "Z"; 2 -> "%s%04d".format(if (r.nextBoolean()) "+" else "-", r.nextInt(1500)); 3 -> "+%d".format(r.nextInt(100000)); else -> "GMT" }
            same(digits + gap + tail)
        }
    }
}
