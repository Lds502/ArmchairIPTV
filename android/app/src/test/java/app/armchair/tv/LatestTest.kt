package app.armchair.tv

import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.job
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.yield
import org.junit.Assert.assertEquals
import org.junit.Test

class LatestTest {
    @Test fun aSlowOldLoadDoesNotLandOnANewOne() = runBlocking {
        var shown = ""
        val slow = CompletableDeferred<Unit>(); val latest = Latest()
        coroutineScope {
            latest.start(this) { slow.await(); shown = "old" }
            yield()
            latest.start(this) { shown = "new" }
            yield(); slow.complete(Unit)
        }
        assertEquals("new", shown)
    }

    @Test fun aRunningJobCanBecomeTheLatest() = runBlocking {
        val log = ArrayList<String>(); val hold = CompletableDeferred<Unit>(); val latest = Latest()
        coroutineScope {
            latest.start(this) { hold.await(); log += "first" }
            yield()
            launch { latest.take(coroutineContext.job); log += "second"; hold.complete(Unit); yield(); log += "still second" }
        }
        assertEquals(listOf("second", "still second"), log)
    }
}
