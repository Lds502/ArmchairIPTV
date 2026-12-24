package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.DataInputStream
import java.io.DataOutputStream

class VodCompactTest {
    @Test fun growsFromNothingAndReadsBack() {
        val b = VodCompact.Builder("movie", 0)
        for (i in 0 until 1000) b.add("$i", "Film É $i", "http://p/$i.jpg", "7.${i % 10}", "20${10 + i % 10}", "mkv")
        val bytes = ByteArrayOutputStream().also { b.build(5L).writeTo(DataOutputStream(it)) }.toByteArray()
        val c = VodCompact.readFrom(DataInputStream(ByteArrayInputStream(bytes)), "movie")!!
        assertEquals(1000, c.size); assertEquals(5L, c.at)
        assertEquals(listOf("999", "Film É 999", "http://p/999.jpg", "7.9", "2019", "mkv"), c.fields(999))
        assertEquals(listOf("Film É 999"), c.search(listOf("999", "é"), "film", 5).map { it.name })
    }

    @Test fun theCountComesFromTheStartOfTheFile() {
        val b = VodCompact.Builder("movie", 0); repeat(42) { b.add("$it", "n", "", "", "", "") }
        val bytes = ByteArrayOutputStream().also { val o = DataOutputStream(it); o.writeInt(0x564F4432); o.writeUTF("mine"); b.build(5L).writeTo(o) }.toByteArray()
        fun size(key: String, from: ByteArray = bytes) = VodCompact.savedSize(DataInputStream(ByteArrayInputStream(from)), key)
        assertEquals(42, size("mine", bytes.copyOf(22)))
        assertEquals(null, size("another login"))
        assertEquals(null, size("mine", byteArrayOf(0) + bytes))
    }

    @Test fun anEmptyListIsEmpty() = assertEquals(0, VodCompact.Builder("movie", 0).build(0L).size)
}
