package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.net.InetAddress
import java.net.ServerSocket
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

class TimeShiftTest {
    @Test fun leftoversAreTheKeptPartsOfBothKinds() {
        val cache = File(System.getProperty("java.io.tmpdir"), "shift-test-" + System.nanoTime())
        assertEquals(emptyList<File>(), TimeShift.leftovers(cache))
        for (p in listOf("timeshift/1/0.ts", "recbuf/2/0.bin", "logos/a.png")) File(cache, p).apply { parentFile!!.mkdirs(); writeText("x") }
        assertEquals(listOf(File(cache, "timeshift/1"), File(cache, "recbuf/2")), TimeShift.leftovers(cache))
        cache.deleteRecursively()
    }

    @Test fun aPartThatFailedIsFetchedAgainAFewTimes() {
        val w = Wanted(3)
        assertTrue("a" in w)
        assertTrue(w.failed("a")); assertTrue("a" in w)
        assertTrue(w.failed("a")); assertTrue("a" in w)
        assertTrue(!w.failed("a")); assertTrue("a" !in w)
        w.failed("b"); w.done("b"); assertTrue("b" !in w)
    }

    @Test fun keepsNoMoreThanLeavesTheDeviceItsSpace() {
        val mb = 1024L * 1024
        assertEquals(3500 * mb, TimeShift.spaceFor(1000 * mb, 3000 * mb))
        assertEquals(800 * mb, TimeShift.spaceFor(1000 * mb, 300 * mb))       // 200 MB have to go
        assertEquals(0L, TimeShift.spaceFor(100 * mb, 100 * mb))
    }

    @Test(timeout = 20_000) fun stoppingCancelsTheDownloadAndClearsTheFolder() {
        val server = ServerSocket(0, 16, InetAddress.getByName("127.0.0.1"))
        val asked = CountDownLatch(1); val dropped = CountDownLatch(1)
        thread(isDaemon = true) {
            while (true) {
                val c = try { server.accept() } catch (_: Exception) { break }
                thread(isDaemon = true) {
                    val r = c.getInputStream().bufferedReader(); val path = r.readLine().split(' ')[1]
                    while (r.readLine().orEmpty().isNotEmpty()) { }
                    val o = c.getOutputStream()
                    if (path == "/a.m3u8") {
                        val b = "#EXTM3U\n#EXTINF:6,\n1.ts\n#EXTINF:6,\n2.ts\n"
                        o.write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: ${b.length}\r\n\r\n$b".toByteArray()); o.flush()
                    } else {
                        o.write("HTTP/1.1 200 OK\r\nContent-Length: 1000000\r\n\r\nabc".toByteArray()); o.flush()
                        asked.countDown()
                        try { c.getInputStream().read() } catch (_: Exception) { }      // nothing more comes: only the other end can end it
                        dropped.countDown()
                    }
                }
            }
        }
        val dir = File(System.getProperty("java.io.tmpdir"), "shift-test-" + System.nanoTime())
        val t = TimeShift("http://127.0.0.1:${server.localPort}/a.m3u8", 60_000L, dir).start()
        asked.await(); Thread.sleep(300)      // the download is now waiting for more
        val from = System.nanoTime()
        t.stop()
        assertTrue("stop waits", System.nanoTime() - from < 200_000_000L)
        assertTrue("the download goes on", dropped.await(3, TimeUnit.SECONDS))
        val end = System.nanoTime() + 3_000_000_000L
        while (dir.exists() && System.nanoTime() < end) Thread.sleep(20)
        assertTrue("parts left behind", !dir.exists())
        server.close()
    }

    @Test(timeout = 20_000) fun stoppingWhileThePlayerWaitsForTheFirstPartsIsNotACrash() {
        val silent = ServerSocket(0, 16, InetAddress.getByName("127.0.0.1"))      // takes the request and never answers it
        val crash = java.util.concurrent.atomic.AtomicReference<Throwable>()
        val before = Thread.getDefaultUncaughtExceptionHandler()
        Thread.setDefaultUncaughtExceptionHandler { _, e -> crash.set(e) }
        try {
            val t = TimeShift("http://127.0.0.1:${silent.localPort}/a.m3u8", 60_000L, File(System.getProperty("java.io.tmpdir"), "shift-test-" + System.nanoTime())).start()
            java.net.Socket("127.0.0.1", java.net.URI(t.url).port).use { player ->
                player.getOutputStream().write("GET /live.m3u8 HTTP/1.1\r\n\r\n".toByteArray())
                Thread.sleep(600)
                t.stop()
                try { player.getInputStream().read() } catch (_: java.io.IOException) { }
                Thread.sleep(200)
            }
        } finally { Thread.setDefaultUncaughtExceptionHandler(before); silent.close() }
        assertEquals(null, crash.get())
    }
}
