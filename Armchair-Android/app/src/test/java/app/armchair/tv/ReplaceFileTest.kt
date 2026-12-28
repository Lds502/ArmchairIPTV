package app.armchair.tv

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Test
import java.io.File

class ReplaceFileTest {
    private val dir = File(System.getProperty("java.io.tmpdir"), "replace-test-" + System.nanoTime()).also { it.mkdirs() }

    @Test fun twoWritersOfOneFileDoNotMix() {
        val f = File(dir, "guide.xml")
        val a = ByteArray(1000) { 1 }; val b = ByteArray(500) { 2 }
        replaceFile(f) { t ->
            t.outputStream().use { o -> o.write(a, 0, 400); replaceFile(f) { t2 -> t2.writeBytes(b) }; assertArrayEquals(b, f.readBytes()); o.write(a, 400, 600) }
        }
        assertArrayEquals(a, f.readBytes())
        assertEquals(listOf("guide.xml"), dir.list()!!.toList())
        dir.deleteRecursively()
    }

    @Test fun aFailedWriteLeavesTheOldFile() {
        val f = File(dir, "guide.xml").also { it.writeText("old") }
        try { replaceFile(f) { it.writeText("ne"); error("cut off") } } catch (_: IllegalStateException) { }
        assertEquals("old", f.readText()); assertEquals(1, dir.list()!!.size)
        dir.deleteRecursively()
    }
}
