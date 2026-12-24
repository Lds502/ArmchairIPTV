package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Test
import java.io.File

class TimeShiftTest {
    @Test fun leftoversAreTheKeptPartsOfBothKinds() {
        val cache = File(System.getProperty("java.io.tmpdir"), "shift-test-" + System.nanoTime())
        assertEquals(emptyList<File>(), TimeShift.leftovers(cache))
        for (p in listOf("timeshift/1/0.ts", "recbuf/2/0.bin", "logos/a.png")) File(cache, p).apply { parentFile!!.mkdirs(); writeText("x") }
        assertEquals(listOf(File(cache, "timeshift/1"), File(cache, "recbuf/2")), TimeShift.leftovers(cache))
        cache.deleteRecursively()
    }
}
