package app.armchair.tv

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch

/** One piece of work at a time: starting the next cancels the one before, so an old result cannot land on top of a newer one. */
class Latest {
    private var job: Job? = null
    fun cancel() { job?.cancel(); job = null }
    fun start(scope: CoroutineScope, block: suspend CoroutineScope.() -> Unit) { cancel(); job = scope.launch(block = block) }
    /** [j], already running, is now the latest. */
    fun take(j: Job) { if (job !== j) { cancel(); job = j } }
    suspend fun join() { job?.join() }
}
