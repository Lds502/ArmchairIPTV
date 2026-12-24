package app.armchair.tv

import androidx.media3.common.C
import androidx.media3.common.Timeline
import androidx.media3.exoplayer.LoadControl
import androidx.media3.exoplayer.analytics.PlayerId
import org.junit.Assert.assertEquals
import org.junit.Test

class BuffersTest {
    private val id = PlayerId("test")
    private fun at(bufferedMs: Long) = LoadControl.Parameters(id, Timeline.EMPTY, LoadControl.EMPTY_MEDIA_PERIOD_ID, 0L, bufferedMs * 1000, 1f, true, false, C.TIME_UNSET, C.TIME_UNSET)
    /** How far it loads ahead, starting from nothing. */
    private fun LoadControl.loadsTo(): Long { var ms = 0L; while (ms < 300_000 && shouldContinueLoading(at(ms))) ms += 500; return ms }

    @Test fun aPreviewTakenToFullScreenLoadsAsFarAsAFreshPlayer() {
        for (bufMs in listOf(5_000, 15_000, 60_000)) {
            val fresh = SwitchingLoadControl(true, bufMs, full = true).also { it.onPrepared(id) }
            val taken = SwitchingLoadControl(true, bufMs, full = false).also { it.onPrepared(id) }
            assertEquals(6_000L, taken.loadsTo())
            taken.full = true
            assertEquals(maxOf(50_000L, bufMs * 3L), taken.loadsTo())
            assertEquals(fresh.loadsTo(), taken.loadsTo())
            assertEquals(fresh.getBackBufferDurationUs(id), taken.getBackBufferDurationUs(id))
            taken.full = false
            assertEquals(false, taken.shouldContinueLoading(at(6_000)))
        }
    }

    @Test fun aNormalBoxKeepsItsPreviewLimits() {
        val c = SwitchingLoadControl(false, 15_000, full = false).also { it.onPrepared(id) }
        assertEquals(50_000L, c.loadsTo())
        assertEquals(20_000_000L, c.getBackBufferDurationUs(id))
    }
}
