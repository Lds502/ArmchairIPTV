package app.armchair.tv

import org.junit.Assert.assertEquals
import org.junit.Test

class LeavingTest {
    @Test fun aFilmPausesAndALiveChannelStops() {
        assertEquals(Leaving.PAUSE, leaving(vod = true, recorded = false, shift = false))
        assertEquals(Leaving.STOP, leaving(vod = false, recorded = false, shift = false))
        assertEquals(Leaving.STOP, leaving(vod = false, recorded = false, shift = true))
    }

    @Test fun aPlayerThatIsBeingRecordedGoesOn() {
        assertEquals(Leaving.MUTE, leaving(vod = false, recorded = true, shift = false))
        assertEquals(Leaving.STOP, leaving(vod = false, recorded = true, shift = true))
    }
}
