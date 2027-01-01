package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class UpdaterTest {
    private fun asset(n: String) = Updater.Asset(n, "https://github.com/x/y/releases/download/v/$n", 10)
    private fun rel(tag: String, pre: Boolean, vararg names: String) = Updater.Release(tag, "", "https://github.com/x/y/releases/tag/$tag", pre, names.map { asset(it) })

    @Test fun versions() {
        assertEquals(1, Updater.compare("0.9.2", "0.9.1"))
        assertEquals(0, Updater.compare("v0.9.2", "0.9.2"))
        assertEquals(0, Updater.compare("0.9", "0.9.0"))
        assertEquals(1, Updater.compare("0.10.0", "0.9.9"))
        assertEquals(1, Updater.compare("1.0", "0.99.99"))
        assertEquals(0, Updater.compare("0.9.2-beta", "0.9.2"))
        assertEquals(-1, Updater.compare("nightly", "0.9.2"))
        assertEquals(0, Updater.compare("nightly", "latest"))
        assertEquals(listOf(1, 2, 3), Updater.parseVersion("v1.2.3"))
        assertNull(Updater.parseVersion(""))
        assertNull(Updater.parseVersion("v"))
    }

    @Test fun picksTheNewestFile() {
        val list = listOf(
            rel("v0.9.3", true, Updater.APK_NAME, Updater.SUMS_NAME, "ArmchairIPTV-linux-x86_64.AppImage"),
            rel("v0.9.2", false, Updater.APK_NAME),
            rel("nightly", false))
        val o = Updater.pick(list, "0.9.2", true)
        assertNotNull(o)
        assertEquals("0.9.3", o!!.version)
        assertTrue(o.canInstall)
        assertNull(Updater.pick(list, "0.9.2", false))      // the only newer one is a pre-release
        assertNull(Updater.pick(list, "0.9.3", true))       // already on it
        assertNull(Updater.pick(list, "0.9.9", true))       // ahead of every release
        val s = Updater.pick(list, "0.9.1", false)!!        // the stable 0.9.2 has an apk but no checksum list
        assertEquals("0.9.2", s.version)
        assertNotNull(s.file)
        assertFalse(s.canInstall)
    }

    @Test fun checksums() {
        val abc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
        val sums = abc + "  ArmchairIPTV-android.apk\n" + "A".repeat(64) + " *ArmchairIPTV-linux-x86_64.AppImage\r\n" + "short  nothing\n" + abc + "  other name.bin"
        assertEquals(abc, Updater.checksumFor(sums, "ArmchairIPTV-android.apk"))
        assertEquals("a".repeat(64), Updater.checksumFor(sums, "ArmchairIPTV-linux-x86_64.AppImage"))
        assertEquals(abc, Updater.checksumFor(sums, "other name.bin"))
        assertEquals("", Updater.checksumFor(sums, "missing"))
        assertEquals("", Updater.checksumFor(sums, "android.apk"))      // the whole name, not the end of one
        assertEquals("", Updater.checksumFor("", "x"))
    }

    @Test fun fileHash() {
        val f = java.io.File.createTempFile("armchair", ".bin")
        try {
            f.writeText("abc")
            assertEquals("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", Updater.sha256(f))
        } finally { f.delete() }
    }

    @Test fun onlyGithubIsTrusted() {
        assertTrue(Updater.fromGithub("https://github.com/Lds502/ArmchairIPTV/releases/download/v0.9.3/a.apk"))
        assertTrue(Updater.fromGithub("https://objects.githubusercontent.com/x"))
        assertFalse(Updater.fromGithub("http://github.com/x"))
        assertFalse(Updater.fromGithub("https://evilgithub.com/x"))
        assertFalse(Updater.fromGithub("https://github.com.evil.example/x"))
        assertFalse(Updater.fromGithub("not a url"))
    }

    @Test fun notesAreShortAndPlain() {
        val n = Updater.plainNotes("## What's new\n\n* **Fixes** the `list`\n- Second\n\n" + "x".repeat(300))
        assertEquals("What's new\nFixes the list\nSecond\n" + "x".repeat(107) + "...", n)
    }
}
