package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.io.IOException
import java.io.OutputStream

class RecorderTest {
    private val mb = 1024 * 1024

    private class Count : OutputStream() {
        var n = 0L
        override fun write(b: Int) { n++ }
        override fun write(b: ByteArray, off: Int, len: Int) { n += len }
    }

    @Test fun aRecordingStopsBeforeTheStorageIsFullAndKeepsWhatItWrote() {
        val file = Count(); val at = 300L * mb
        val o = RoomStream({ at - file.n }) { file }
        val e = assertThrows(IOException::class.java) { repeat(400) { o.write(ByteArray(mb)) } }
        assertTrue(e.message!!.startsWith("the storage is full"))
        assertTrue("wrote ${file.n / mb} MB", file.n / mb in 200..216)
    }

    @Test fun aRecordingDoesNotStartWithoutRoom() {
        assertThrows(IOException::class.java) { RoomStream({ 150L * mb }) { error("opened") } }
    }

    @Test fun aStorageThatDoesNotSayIsWrittenTo() {
        val file = Count()
        RoomStream({ 0L }) { file }.use { o -> repeat(40) { o.write(ByteArray(mb)) } }
        assertEquals(40L * mb, file.n)
    }

    @Test fun aSecondRecordingInTheSameMinuteKeepsTheFirst() {
        val dir = File(System.getProperty("java.io.tmpdir"), "rec-test-" + System.nanoTime()).apply { mkdirs() }
        val made = List(3) { Recorder.newFile(dir, "BBC_One__20261224_1530").apply { writeText("x") } }
        assertEquals(listOf("BBC_One__20261224_1530.ts", "BBC_One__20261224_1530_2.ts", "BBC_One__20261224_1530_3.ts"), made.map { it.name })
        assertEquals(listOf("BBC One", "BBC One", "BBC One"), made.map { Recorder.title(it) })
        dir.deleteRecursively()
    }
}
