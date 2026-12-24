@file:androidx.annotation.OptIn(androidx.media3.common.util.UnstableApi::class)

package app.armchair.tv

import androidx.media3.common.C
import androidx.media3.common.Timeline
import androidx.media3.exoplayer.DefaultLoadControl
import androidx.media3.exoplayer.LoadControl
import androidx.media3.exoplayer.analytics.PlayerId
import androidx.media3.exoplayer.source.MediaSource
import androidx.media3.exoplayer.source.TrackGroupArray
import androidx.media3.exoplayer.trackselection.ExoTrackSelection
import androidx.media3.exoplayer.upstream.DefaultAllocator

/** How far a player loads ahead (it starts below [minMs] and stops at [maxMs]), and how much it needs to start and to go on after a stall. */
class BufferLimits(val minMs: Int, val maxMs: Int, val startMs: Int, val resumeMs: Int)

/** Full screen: starts after 1 s of picture (the default waits 2.5 s) and after a stall resumes at 2 s (default 5 s). */
fun fullLimits(bufMs: Int) = BufferLimits(bufMs, maxOf(50_000, bufMs * 3), 1_000, 2_000)

/** The preview tile: a small box loads less, for the memory and because the picture is only a thumbnail. */
fun previewLimits(lowEnd: Boolean) = if (lowEnd) BufferLimits(1500, 6000, 800, 1500)
    else BufferLimits(DefaultLoadControl.DEFAULT_MIN_BUFFER_MS, DefaultLoadControl.DEFAULT_MAX_BUFFER_MS,
        DefaultLoadControl.DEFAULT_BUFFER_FOR_PLAYBACK_MS, DefaultLoadControl.DEFAULT_BUFFER_FOR_PLAYBACK_AFTER_REBUFFER_MS)

/** Loading limits that change as a player goes between the preview tile and full screen: a player cannot be given another load control once it is made. */
class SwitchingLoadControl(private val lowEnd: Boolean, bufMs: Int, @Volatile var full: Boolean) : LoadControl {
    private val memory = DefaultAllocator(true, C.DEFAULT_BUFFER_SEGMENT_SIZE)
    // The last 20 s are kept: a short step back is then instant, not a new request (a small box keeps 10 s, and stops loading at about 24 MB, to spare
    // its memory). The same for both, as a player asks for it only once.
    private fun control(l: BufferLimits, pastMemory: Boolean) = DefaultLoadControl.Builder().setAllocator(memory).setBufferDurationsMs(l.minMs, l.maxMs, l.startMs, l.resumeMs)
        .setBackBuffer(if (lowEnd) 10_000 else 20_000, true).apply { if (lowEnd) setTargetBufferBytes(24 * 1024 * 1024) }
        .setPrioritizeTimeOverSizeThresholds(pastMemory).build()
    private val tile = control(previewLimits(lowEnd), false)
    private val screen = control(fullLimits(bufMs), !lowEnd)
    private val now get() = if (full) screen else tile

    override fun onPrepared(playerId: PlayerId) { tile.onPrepared(playerId); screen.onPrepared(playerId) }
    override fun onTracksSelected(p: LoadControl.Parameters, groups: TrackGroupArray, selections: Array<out ExoTrackSelection?>) {
        tile.onTracksSelected(p, groups, selections); screen.onTracksSelected(p, groups, selections)
    }
    override fun onStopped(playerId: PlayerId) { tile.onStopped(playerId); screen.onStopped(playerId) }
    override fun onReleased(playerId: PlayerId) { tile.onReleased(playerId); screen.onReleased(playerId) }
    override fun getAllocator() = memory
    override fun getBackBufferDurationUs(playerId: PlayerId) = screen.getBackBufferDurationUs(playerId)
    override fun retainBackBufferFromKeyframe(playerId: PlayerId) = screen.retainBackBufferFromKeyframe(playerId)
    override fun shouldContinueLoading(p: LoadControl.Parameters) = now.shouldContinueLoading(p)
    override fun shouldStartPlayback(p: LoadControl.Parameters) = now.shouldStartPlayback(p)
    override fun shouldContinuePreloading(timeline: Timeline, id: MediaSource.MediaPeriodId, bufferedDurationUs: Long) = now.shouldContinuePreloading(timeline, id, bufferedDurationUs)
}
