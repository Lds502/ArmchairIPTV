package app.armchair.tv

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.IOException
import java.io.OutputStream
import java.util.Random
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

class TeeTest {
    private val rnd = Random(3)
    /** Bytes that never look like a packet start, so they are written just as they came. */
    private fun plain(n: Int) = ByteArray(n) { (rnd.nextInt(60)).toByte() }
    private fun packets(n: Int) = ByteArray(n * 188) { if (it % 188 == 0) 0x47 else (it % 60).toByte() }
    private fun RecTap.feed(all: ByteArray, from: Int = 0, to: Int = all.size) { var p = from; while (p < to) { val n = minOf(1 + rnd.nextInt(9000), to - p); receive(all, p, n); p += n } }
    private fun tmp() = File(System.getProperty("java.io.tmpdir"), "tee-test-" + System.nanoTime())
    private fun HeldBytes.all() = ByteArrayOutputStream().also { o -> read { b, off, len -> o.write(b, off, len) } }.toByteArray()

    /** Where the one-piece copy began: the first whole packet at or after the wanted byte. */
    private fun reference(all: ByteArray, held: Int, want: Int): ByteArray {
        val a = all.copyOfRange(all.size - held, all.size)
        var from = a.size - want
        for (i in from until minOf(from + 188, a.size)) if (a[i].toInt() == 0x47 && (i + 188 >= a.size || a[i + 188].toInt() == 0x47)) { from = i; break }
        return a.copyOfRange(from, a.size)
    }

    @Test fun theLastBytesHeldAreTheSameFromMemoryDiskAndOnePiece() {
        val all = packets(60_000)      // 11 MB: more than the ring holds
        val mem = RecTap().apply { keep = 9_000_000 }
        val dsk = RecTap().apply { disk = DiskRing(tmp(), 9_000_000L) }
        mem.feed(all); dsk.feed(all)
        for (tap in listOf(mem, dsk)) for (want in listOf(0, 1, 100, 188, 5000, 300_001, 4_194_304, 8_000_000)) {
            assertArrayEquals("want $want", reference(all, tap.held().toInt(), want), tap.last(want.toLong()).all())
        }
        dsk.close()
    }

    @Test fun heldBytesOutliveThePlayer() {
        val all = packets(30_000)
        val dir = tmp(); val tap = RecTap().apply { disk = DiskRing(dir, 9_000_000L) }
        tap.feed(all)
        val h = tap.last(all.size.toLong())
        tap.close()
        assertTrue(!dir.exists())
        assertArrayEquals(all, h.all())
    }

    @Test(timeout = 20_000) fun aSlowDiskDoesNotHoldTheDownloadAndNothingIsLost() {
        val all = plain(6_000_000)
        val go = CountDownLatch(1); val stuck = CountDownLatch(1); val file = ByteArrayOutputStream()
        val slow = object : OutputStream() {
            override fun write(b: Int) = error("one byte")
            override fun write(b: ByteArray, off: Int, len: Int) { if (len > 0) { stuck.countDown(); go.await(); file.write(b, off, len) } }
        }
        val tap = RecTap().apply { keep = 40_000_000 }
        tap.feed(all, 0, 3_000_000)
        val q = ByteQueue()
        val writer = thread { writeTap(tap, q, 1_500_000, 500_000, slow) { } }
        stuck.await()
        val player = thread { tap.feed(all, 3_000_000, 6_000_000) }
        player.join(5000)
        assertTrue("the download waits for the disk", !player.isAlive)
        go.countDown(); q.close(); writer.join()
        assertArrayEquals(all.copyOfRange(1_000_000, all.size), file.toByteArray())
        assertEquals(null, tap.out)
        tap.feed(all, 0, 1000); assertTrue(tap.held() > 0)
    }

    @Test(timeout = 20_000) fun aFullQueueWaitsForRoomButNotForAFailedDisk() {
        val q = ByteQueue(cap = 1000)
        q.put(ByteArray(1000))
        val put = thread { q.put(ByteArray(1)) }
        put.join(200); assertTrue(put.isAlive)
        q.take(); put.join()

        val tap = RecTap()
        val bad = object : OutputStream() { override fun write(b: Int) = throw IOException("full"); override fun write(b: ByteArray, off: Int, len: Int) = throw IOException("full") }
        val q2 = ByteQueue(cap = 1000); var said = ""
        val writer = thread { try { writeTap(tap, q2, 0, 0, bad) { } } catch (e: IOException) { said = e.message!! } }
        while (tap.out == null) Thread.sleep(5)
        repeat(50) { tap.receive(ByteArray(900), 0, 900) }
        writer.join()
        assertEquals("full", said); assertEquals(null, tap.out)
    }

    @Test fun keepsRecentDownloadOnlyWhenAskedAndWithoutRewind() {
        assertTrue(keepsRecent("on", 0))
        assertTrue(!keepsRecent("off", 0))
        assertTrue(!keepsRecent("on", 30))
    }

    @Test(timeout = 20_000) fun withNothingKeptARecordingStartsFromTheNextDownload() {
        val all = packets(3000); val tap = RecTap()
        tap.feed(all, 0, 188 * 1000)
        val q = ByteQueue(); val file = ByteArrayOutputStream()
        val writer = thread { writeTap(tap, q, 1_500_000, 500_000, file) { } }
        while (tap.out == null) Thread.sleep(5)
        tap.feed(all, 188 * 1000, all.size)
        q.close(); writer.join()
        assertArrayEquals(all.copyOfRange(188 * 1000, all.size), file.toByteArray())
    }

    @Test fun startsAtTheKeyFrameThePictureIsOn() {
        fun packet(pid: Int, start: Boolean, key: Boolean, tag: Int) = ByteArray(188) { tag.toByte() }.also {
            it[0] = 0x47; it[1] = ((if (start) 0x40 else 0) or (pid shr 8)).toByte(); it[2] = pid.toByte(); it[3] = 0x30; it[4] = 1; it[5] = if (key) 0x40 else 0
        }
        fun table(pid: Int, vararg body: Int) = ByteArray(188) { -1 }.also { it[0] = 0x47; it[1] = (0x40 or (pid shr 8)).toByte(); it[2] = pid.toByte(); it[3] = 0x10; it[4] = 0; body.forEachIndexed { i, v -> it[5 + i] = v.toByte() } }
        val pat = table(0, 0, 0xB0, 13, 0, 1, 0xC1, 0, 0, 0, 1, 0xE1, 0x00, 0, 0, 0, 0)
        val pmt = table(0x100, 2, 0xB0, 18, 0, 1, 0xC1, 0, 0, 0xE1, 1, 0xF0, 0, 0x1B, 0xE1, 1, 0xF0, 0, 0, 0, 0, 0)
        var all = pat + pmt
        for (g in 0 until 6) for (i in 0 until 50) all += packet(0x101, i == 0, i == 0, g + 1)
        val tap = RecTap().apply { keep = 40_000_000 }
        tap.feed(all)
        val o = ByteArrayOutputStream(); val q = ByteQueue(); q.close()
        val group = 50 * 188
        writeTap(tap, q, 2L * group + 30 * 188, all.size.toLong(), o) { }       // the picture is 20 packets into the fourth of six groups
        assertArrayEquals(pat + pmt + all.copyOfRange(all.size - 3 * group, all.size), o.toByteArray())
    }

    @Test fun aRecordingOfAPlayerAlreadyLetGoOfEnds() {
        val tap = RecTap()
        tap.close()
        val t = thread(isDaemon = true) { writeTap(tap, ByteQueue(), 0L, 0L, ByteArrayOutputStream()) {} }
        t.join(2000)
        assertTrue("still waiting", !t.isAlive)
    }
}
