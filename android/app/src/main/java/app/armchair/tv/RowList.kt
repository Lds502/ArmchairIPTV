package app.armchair.tv

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.os.Handler
import android.os.HandlerThread
import android.os.Process
import android.os.SystemClock
import android.text.TextPaint
import android.text.TextUtils
import android.util.LruCache
import android.view.View
import android.view.ViewGroup
import androidx.core.content.res.ResourcesCompat
import androidx.recyclerview.widget.LinearLayoutManager
import androidx.recyclerview.widget.RecyclerView
import coil.imageLoader
import coil.request.ImageRequest

/*
 * The channel rows as ordinary Android views in a RecyclerView, the way TiviMate and the TV apps from Google do it.
 * A dozen row views are made once and reused as the list scrolls; a key press only changes a few fields on them and redraws two.
 * Compose, which has to re-run its layout for every row that scrolls in, is too heavy for a small stick.
 * The look is the same as the Compose rows (GuideRow in Tv.kt): the same sizes, colours and positions, in pixels.
 * Settings > Layout > Channel list picks which one is used.
 */

/** What every row shares. A change redraws them all. All sizes are pixels. */
data class RowSpec(
    val fs: Float, val density: Float, val chanW: Float, val rowH: Float, val axisW: Float, val perMs: Float,
    val listMode: Boolean, val winStart: Long, val now: Long, val titles: Boolean, val corner: Float, val motion: Boolean, val span: Long, val lite: Boolean,
    val text: Int, val muted: Int, val accent: Int, val bg: Int, val cell: Int, val cellLo: Int, val cellHi: Int, val line: Int, val star: Int,
    val fontId: String
)

/** Paints, fonts, shortened-text cache and logo pictures, shared by all the rows. */
class RowKit(val ctx: Context) {
    val density = ctx.resources.displayMetrics.density
    val paint = TextPaint(Paint.ANTI_ALIAS_FLAG)
    val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    val bmpPaint = Paint(Paint.FILTER_BITMAP_FLAG or Paint.ANTI_ALIAS_FLAG)
    var regular: Typeface = Typeface.DEFAULT
    var bold: Typeface = Typeface.DEFAULT_BOLD
    private val symbols: Typeface? = try { ResourcesCompat.getFont(ctx, R.font.symbols) } catch (_: Exception) { null }
    private var fontKey = ""
    class Ell(val text: String, val w: Float)
    /** What has been measured for one text: up to four (kind, size, room) cases. Looked up by the text alone, so a lookup builds no key. */
    private class Slot { val k = CharArray(4); val s = IntArray(4); val a = IntArray(4); val e = arrayOfNulls<Ell>(4); var next = 0 }
    private val ell = LruCache<String, Slot>(if (Th.lowEnd) 1500 else 3000)
    var onLogo: (() -> Unit)? = null
    private val asked: MutableSet<String> = java.util.Collections.synchronizedSet(HashSet())
    /** A small box: text is measured and logos are fetched ahead of the scrolling, on a second thread, and logos are kept at the size they are drawn. */
    val lowEnd = Th.lowEnd
    private val warmPaint = TextPaint(Paint.ANTI_ALIAS_FLAG)
    private var warmer: Handler? = null
    @Volatile private var warmGen = 0

    /** The typefaces for the font chosen in Settings (the same families the Compose text uses). */
    fun fonts(id: String) {
        if (id == fontKey) return
        fontKey = id; ell.evictAll()
        fun res(n: String): Typeface? {
            val r = ctx.resources.getIdentifier(n, "font", ctx.packageName)
            return if (r != 0) try { ResourcesCompat.getFont(ctx, r) } catch (_: Exception) { null } else null
        }
        when (id) {
            "sans" -> { regular = Typeface.SANS_SERIF; bold = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD) }
            "serif" -> { regular = Typeface.SERIF; bold = Typeface.create(Typeface.SERIF, Typeface.BOLD) }
            "mono" -> { regular = Typeface.MONOSPACE; bold = Typeface.create(Typeface.MONOSPACE, Typeface.BOLD) }
            "casual" -> { regular = Typeface.create("cursive", Typeface.NORMAL); bold = Typeface.create("cursive", Typeface.BOLD) }
            else -> {
                val r = res("notosans_regular")
                if (r != null) { regular = r; bold = res("notosans_bold") ?: Typeface.create(r, Typeface.BOLD) }
                else { regular = Typeface.DEFAULT; bold = Typeface.DEFAULT_BOLD }
            }
        }
    }

    /** [text] as it will be drawn in [avail] pixels: cut with "…" if it is too long, with its width. Remembered. */
    fun fit(text: String, size: Float, isBold: Boolean, sym: Boolean, avail: Float, p: TextPaint = paint): Ell {
        val kind = if (sym) 's' else if (isBold) 'b' else 'r'
        val si = size.toInt(); val ai = avail.toInt()
        val have = ell.get(text)
        if (have != null) synchronized(have) {
            for (i in 0 until 4) { val x = have.e[i]; if (x != null && have.k[i] == kind && have.s[i] == si && have.a[i] == ai) return x }
        }
        set(size, isBold, sym, p)
        val w = p.measureText(text)
        val e = if (w <= avail) Ell(text, w) else { val t = TextUtils.ellipsize(text, p, avail, TextUtils.TruncateAt.END).toString(); Ell(t, p.measureText(t)) }
        val slot = have ?: Slot().also { ell.put(text, it) }
        synchronized(slot) { val i = slot.next; slot.next = (i + 1) and 3; slot.k[i] = kind; slot.s[i] = si; slot.a[i] = ai; slot.e[i] = e }
        return e
    }

    fun set(size: Float, isBold: Boolean, sym: Boolean = false, p: TextPaint = paint) {
        p.textSize = size
        p.typeface = if (sym) (symbols ?: regular) else if (isBold) bold else regular
    }

    /** Runs [work] on the background thread, replacing any earlier job that has not started. [work] is given a check that says whether it has been replaced. */
    fun warm(work: (alive: () -> Boolean) -> Unit) {
        if (!lowEnd) return
        val h = warmer ?: Handler(HandlerThread("armchair-warm", Process.THREAD_PRIORITY_BACKGROUND).also { it.start() }.looper).also { warmer = it }
        val g = ++warmGen
        h.removeCallbacksAndMessages(null)
        h.post { try { work { g == warmGen } } catch (_: Exception) { } }
    }

    /** Measures a row's texts (what its first draw would) and asks for its logo, without touching the paint the rows draw with. */
    fun warmRow(c: Channel, s: RowSpec, fav: Boolean, rec: Boolean, blocks: List<Blk>) {
        val f = s.fs; val wp = warmPaint
        val dot = '◉' in c.name
        val clean = if (dot) c.name.replace("◉", "").trim() else c.name
        val starW = if (fav) fit("★", f, false, true, 1e6f, wp).w + f * 0.8f else f * 1.2f
        val recW = if (rec) fit("●", f * 0.9f, false, true, 1e6f, wp).w else 0f
        val ring = if (dot) f * 0.3f + f * 0.85f else 0f
        val avail = s.chanW - f * 6.9f - (if (rec) recW + f * 0.3f else 0f) - starW - ring
        if (avail > 0f) { fit(clean, f, true, false, 1e6f, wp); fit(clean, f, true, false, avail, wp) }
        logo(c.logo, f * 3.2f, s.rowH * 0.72f)
        if (s.listMode) {
            val ni = blocks.indexOfFirst { it.start <= s.now && s.now < it.stop }
            val aw = s.axisW - s.chanW - f * 0.8f
            if (aw > 0f) fit(blocks.getOrNull(ni)?.takeIf { !it.gap }?.title ?: "No information", f * 1.1f, true, false, aw, wp)
        } else if (s.titles) {
            for (b in blocks) {
                val t0 = maxOf(b.start, s.winStart); val t1 = minOf(b.stop, s.winStart + s.span)
                if (t1 <= t0) continue
                val full = s.perMs * (t1 - t0)
                if (full > f * 2.5f) { val room = full - 3 * s.density - f * 0.7f - f * 0.3f; if (room > 0f) fit(b.title, f * 0.9f, false, false, room, wp) }
            }
        }
    }

    /** A logo from the picture cache; one not yet there is fetched, and the rows redraw when it arrives. */
    fun logo(url: String?, boxW: Float, boxH: Float): Bitmap? {
        if (url == null) return null
        // a small box keeps each logo at the size it is drawn (a smaller picture to upload to the graphics chip), under its own cache key
        val key = if (lowEnd) "$url#row" else url
        ctx.imageLoader.memoryCache?.get(coil.memory.MemoryCache.Key(key))?.bitmap?.let { return it }
        if (asked.add(key)) {
            val sz = if (lowEnd) coil.size.Size(boxW.toInt().coerceAtLeast(16), boxH.toInt().coerceAtLeast(16)) else coil.size.Size(200, 200)
            ctx.imageLoader.enqueue(ImageRequest.Builder(ctx).data(url).size(sz).precision(coil.size.Precision.INEXACT)
                .allowRgb565(true).memoryCacheKey(key).crossfade(false).listener(onSuccess = { _, _ -> onLogo?.invoke() }).build())
        }
        return null
    }
}

/** One channel row: number, logo, name, markers, and the programme cells (guide) or now and next (list). */
class RowView(private val kit: RowKit) : View(kit.ctx) {
    var spec: RowSpec? = null
    var c: Channel? = null
    var index = 0
    var cur = false
    var active = false
    var fav = false
    var rec = false
    var blocks: List<Blk> = emptyList()
    var selIdx = -1
    var marqueeT0 = 0L
    var numText = ""
    private val rect = RectF()
    private val dst = RectF()

    override fun onMeasure(w: Int, h: Int) = setMeasuredDimension(MeasureSpec.getSize(w), MeasureSpec.getSize(h))

    private fun base(cy: Float): Float = cy - (kit.paint.ascent() + kit.paint.descent()) / 2f

    override fun onDraw(canvas: Canvas) = drawRow(canvas)

    private fun drawRow(canvas: Canvas) {
        val s = spec ?: return
        val c = c ?: return
        val f = s.fs; val dp = s.density
        val w = width.toFloat(); val h = height.toFloat(); val cy = h / 2f
        val p = kit.paint
        kit.fonts(s.fontId)

        // the chosen row: in the guide just the channel's end of it (the programme has its own highlight)
        if (cur) {
            kit.fill.color = s.cellLo
            if (s.listMode) canvas.drawRect(0f, 0f, w, h - dp, kit.fill)
            else { rect.set(0f, 2 * dp, s.chanW - 2 * dp, h - 2 * dp); canvas.drawRoundRect(rect, s.corner, s.corner, kit.fill) }
        }

        // number, right-aligned in its column
        kit.set(f * 0.95f, false)
        p.color = if (cur) s.accent else s.muted
        val num = numText
        canvas.drawText(num, f * 2.6f - p.measureText(num), base(cy), p)

        // logo, fitted in its box
        val bw = f * 3.2f; val bh = h * 0.72f
        val bm = kit.logo(c.logo, bw, bh)
        if (bm != null && bm.width > 0 && bm.height > 0) {
            val sc = minOf(bw / bm.width, bh / bm.height)
            val dw = bm.width * sc; val dh = bm.height * sc
            val ox = f * 3.2f + (bw - dw) / 2f; val oy = (h - dh) / 2f
            dst.set(ox, oy, ox + dw, oy + dh)
            canvas.drawBitmap(bm, null, dst, kit.bmpPaint)
        }

        // markers at the right edge of the channel end: recording dot, then the favourite star (or an empty gap)
        val starW = if (fav) kit.fit("★", f, false, true, 1e6f).w + f * 0.8f else f * 1.2f
        val recW = if (rec) kit.fit("●", f * 0.9f, false, true, 1e6f).w else 0f
        if (fav) {
            kit.set(f, false, true); p.color = s.star
            canvas.drawText("★", s.chanW - f * 0.4f - (starW - f * 0.8f), base(cy), p)
        }
        if (rec) {
            kit.set(f * 0.9f, false, true); p.color = 0xFFE53935.toInt()
            canvas.drawText("●", s.chanW - starW - recW, base(cy), p)
        }

        // name, with a ring after it when it carries the catch-up sign; cut with "…" before the ring and markers
        val dot = '◉' in c.name
        val clean = if (dot) c.name.replace("◉", "").trim() else c.name
        val nx = f * 6.9f
        val ring = if (dot) f * 0.3f + f * 0.85f else 0f
        val avail = s.chanW - nx - (if (rec) recW + f * 0.3f else 0f) - starW - ring
        val nameColor = if (cur) s.accent else s.text
        var shownW = 0f
        if (avail > 0f) {
            val full = kit.fit(clean, f, true, false, 1e6f)
            kit.set(f, true); p.color = nameColor
            if (cur && s.motion && full.w > avail) {
                // the chosen channel's name scrolls if it is cut off
                val t = SystemClock.uptimeMillis() - marqueeT0 - 900L
                val gap = f * 3f
                val off = if (t <= 0) 0f else (t * 45f * dp / 1000f) % (full.w + gap)
                canvas.save(); canvas.clipRect(nx, 0f, nx + avail, h)
                canvas.drawText(clean, nx - off, base(cy), p)
                canvas.drawText(clean, nx - off + full.w + gap, base(cy), p)
                canvas.restore()
                shownW = avail
                postInvalidateOnAnimation()
            } else {
                val e = kit.fit(clean, f, true, false, avail)
                canvas.drawText(e.text, nx, base(cy), p)
                shownW = e.w
            }
            if (dot) {
                val d = f * 0.85f; val cx = nx + shownW + f * 0.3f + d / 2f
                kit.fill.color = nameColor
                kit.fill.style = Paint.Style.STROKE; kit.fill.strokeWidth = d * 0.12f
                canvas.drawCircle(cx, cy, d * 0.42f, kit.fill)
                kit.fill.style = Paint.Style.FILL
                canvas.drawCircle(cx, cy, d * 0.2f, kit.fill)
            }
        }

        if (s.listMode) drawNowNext(canvas, s, h) else drawCells(canvas, s, h, cy)
    }

    /** The programme cells along the time axis. */
    private fun drawCells(canvas: Canvas, s: RowSpec, h: Float, cy: Float) {
        val f = s.fs; val dp = s.density; val p = kit.paint
        canvas.save()
        canvas.clipRect(s.chanW, 0f, s.chanW + s.perMs * s.span, h)
        for ((bi, b) in blocks.withIndex()) {
            val t0 = maxOf(b.start, s.winStart)
            val t1 = minOf(b.stop, s.winStart + s.span)
            if (t1 <= t0) continue
            val sel = active && bi == selIdx
            val x = s.chanW + s.perMs * (t0 - s.winStart)
            val full = s.perMs * (t1 - t0)
            val w = (full - 3 * dp).coerceAtLeast(0f)
            kit.fill.color = if (sel) s.accent else if (b.gap) s.cell else s.cellHi
            rect.set(x, 2 * dp, x + w, h - 2 * dp)
            canvas.drawRoundRect(rect, s.corner, s.corner, kit.fill)
            if ((cur || s.titles || s.lite) && full > f * 2.5f) {
                val room = w - f * 0.7f - f * 0.3f
                if (room > 0f) {
                    val e = kit.fit(b.title, f * 0.9f, false, false, room)
                    kit.set(f * 0.9f, false); p.color = if (sel) s.bg else s.text
                    canvas.drawText(e.text, x + f * 0.7f, base(cy), p)
                }
            }
        }
        canvas.restore()
    }

    /** The "Channel list" look: the programme on now with its progress, and what is next. */
    private fun drawNowNext(canvas: Canvas, s: RowSpec, h: Float) {
        val f = s.fs; val dp = s.density; val p = kit.paint
        val ni = blocks.indexOfFirst { it.start <= s.now && s.now < it.stop }
        val nowB = blocks.getOrNull(ni)?.takeIf { !it.gap }
        val nextB = blocks.getOrNull(ni + 1)?.takeIf { ni >= 0 && !it.gap }
        val ax = s.chanW + f * 0.4f
        val aw = s.axisW - s.chanW - f * 0.8f
        if (aw <= 0f) return
        kit.set(f * 1.1f, true); val tFm = p.fontMetrics; val tH = tFm.descent - tFm.ascent
        kit.set(f * 0.85f, false); val nFm = p.fontMetrics; val nH = nFm.descent - nFm.ascent
        val gap = f * 0.2f
        val barH = 4 * dp
        var total = tH
        if (nowB != null) total += gap + barH
        if (nextB != null) total += gap + nH
        var y = (h - total) / 2f
        val title = nowB?.title ?: "No information"
        val e = kit.fit(title, f * 1.1f, true, false, aw)
        kit.set(f * 1.1f, true); p.color = if (active) s.accent else s.text
        canvas.drawText(e.text, ax, y - tFm.ascent, p)
        y += tH
        if (nowB != null) {
            y += gap
            val frac = ((s.now - nowB.start).toFloat() / (nowB.stop - nowB.start).coerceAtLeast(1)).coerceIn(0f, 1f)
            val bw = aw * 0.55f
            kit.fill.color = s.line; rect.set(ax, y, ax + bw, y + barH); canvas.drawRoundRect(rect, 2 * dp, 2 * dp, kit.fill)
            kit.fill.color = s.accent
            canvas.save(); canvas.clipRect(ax, y, ax + bw * frac, y + barH); canvas.drawRoundRect(rect, 2 * dp, 2 * dp, kit.fill); canvas.restore()
            y += barH
        }
        if (nextB != null) {
            y += gap
            val ne = kit.fit("Next   ${clock(nextB.start)}   ${nextB.title}", f * 0.85f, false, false, aw)
            kit.set(f * 0.85f, false); p.color = s.muted
            canvas.drawText(ne.text, ax, y - nFm.ascent, p)
        }
    }
}

/** What a row shows while the groups are browsed on a small box: its real programmes (and gaps, as the full guide has them) across the visible window only,
 *  without the hour either side that the full guide keeps for scrolling sideways, and with no selection inside the row. */
fun liteBlocks(epg: EpgIndex?, c: Channel, s: RowSpec): List<Blk> = blocksFor(epg, c, s.winStart, s.winStart + s.span)

class RowAdapter(private val kit: RowKit) : RecyclerView.Adapter<RowAdapter.VH>() {
    class VH(val v: RowView) : RecyclerView.ViewHolder(v)
    private var items: List<Channel> = emptyList()
    private var spec: RowSpec? = null
    private var epg: EpgIndex? = null
    private var favs: Set<String> = emptySet()
    private var recIds: Set<String> = emptySet()
    private var row = -1
    private var active = false
    private var curBlocks: List<Blk> = emptyList()
    private var bi = -1
    private val cache = LruCache<String, List<Blk>>(if (Th.lowEnd) 120 else 200)

    override fun getItemCount() = items.size

    /** What a row draws along the time axis: the visible window only while the groups are being browsed (lite), or the whole stretch. */
    private fun blocksOf(c: Channel, s: RowSpec, isCur: Boolean): List<Blk> {
        if (s.lite) {
            return liteBlocks(epg, c, s)
        }
        if (isCur) return curBlocks
        val key = c.id + "|" + s.winStart
        return cache.get(key) ?: blocksFor(epg, c, s.winStart - 3_600_000L, s.winStart + s.span + 3_600_000L).also { cache.put(key, it) }
    }

    override fun onCreateViewHolder(parent: ViewGroup, type: Int): VH =
        VH(RowView(kit).apply { layoutParams = RecyclerView.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, (spec?.rowH ?: 100f).toInt()) })

    override fun onBindViewHolder(h: VH, pos: Int) = bindRow(h, pos)

    private fun bindRow(h: VH, pos: Int) {
        val s = spec ?: return
        val c = items[pos]; val v = h.v
        v.numText = if (c.num > 0) c.num.toString() else (pos + 1).toString()
        val isCur = pos == row
        if (isCur && !v.cur) v.marqueeT0 = SystemClock.uptimeMillis()
        v.spec = s; v.c = c; v.index = pos; v.cur = isCur; v.active = isCur && active
        v.fav = c.key in favs; v.rec = c.id in recIds
        v.blocks = blocksOf(c, s, isCur)
        v.selIdx = if (isCur && !s.lite) bi else -1
        val lp = v.layoutParams
        if (lp != null && lp.height != s.rowH.toInt()) { lp.height = s.rowH.toInt(); v.layoutParams = lp }
        v.invalidate()
    }

    /** A small box: the rows either side of the chosen one are measured and their logos fetched on a second thread, so scrolling to them has little left to do. */
    private fun warmAround(center: Int, fresh: Boolean) {
        val s = spec ?: return
        val its = items; val ep = epg; val fv = favs; val rc = recIds
        // rows already done for these items and this spec are left alone: stepping one row only needs the row that has come into reach
        if (fresh) synchronized(warmed) { warmed.clear() }
        kit.warm { alive ->
            run {
                for (d in 1..10) for (pos in intArrayOf(center + d, center - d)) {
                    if (!alive()) return@run
                    val c = its.getOrNull(pos) ?: continue
                    if (!synchronized(warmed) { warmed.add(pos) }) continue
                    val key = c.id + "|" + s.winStart
                    // the whole stretch is worked out here even while rows show only the visible window, so moving into the channel list finds it ready
                    val full = cache.get(key) ?: blocksFor(ep, c, s.winStart - 3_600_000L, s.winStart + s.span + 3_600_000L).also { cache.put(key, it) }
                    val blocks = if (s.lite) (liteBlocks(ep, c, s)) else full
                    kit.warmRow(c, s, c.key in fv, c.id in rc, blocks)
                }
            }
        }
    }
    private val warmed = HashSet<Int>()

    /** New facts from the screen: redraws everything if something shared changed, otherwise just the rows that gained or lost the selection. */
    fun update(newItems: List<Channel>, newSpec: RowSpec, newEpg: EpgIndex?, newFavs: Set<String>, newRec: Set<String>, newRow: Int,
               newActive: Boolean, newCur: List<Blk>, newBi: Int) {
        var all = false
        if (newItems !== items) { items = newItems; all = true }
        if (newSpec != spec) { if (spec?.winStart != newSpec.winStart || spec?.span != newSpec.span) cache.evictAll(); spec = newSpec; all = true }
        if (newEpg !== epg) { epg = newEpg; cache.evictAll(); all = true }
        if (newFavs !== favs) { favs = newFavs; all = true }
        if (newRec != recIds) { recIds = newRec; all = true }
        val old = row
        val curChanged = newCur !== curBlocks || newBi != bi || newActive != active
        row = newRow; active = newActive; curBlocks = newCur; bi = newBi
        if (kit.lowEnd && newRow >= 0 && (all || newRow != old)) warmAround(newRow, all)
        if (all) notifyDataSetChanged()
        else if (newRow != old) { if (old in items.indices) notifyItemChanged(old); if (newRow in items.indices) notifyItemChanged(newRow) }
        else if (curChanged && newRow in items.indices) notifyItemChanged(newRow)
    }
}

/** Held by the screen: makes the RecyclerView, feeds it, and scrolls it. */
class RowListCtl {
    private var rv: RecyclerView? = null
    private var lm: LinearLayoutManager? = null
    private var adapter: RowAdapter? = null
    private var top = 0
    private var vis = 1

    fun create(ctx: Context): RecyclerView {
        val kit = RowKit(ctx)
        val a = RowAdapter(kit); adapter = a
        val l = LinearLayoutManager(ctx); lm = l
        val r = RecyclerView(ctx).apply {
            layoutManager = l; adapter = a; itemAnimator = null
            isFocusable = false; isFocusableInTouchMode = false; descendantFocusability = ViewGroup.FOCUS_BLOCK_DESCENDANTS
            overScrollMode = View.OVER_SCROLL_NEVER; isVerticalScrollBarEnabled = false
            setHasFixedSize(true); setItemViewCacheSize(6)
            recycledViewPool.setMaxRecycledViews(0, 20)
        }
        // several logos arrive together while scrolling: on a small box they redraw the rows once, not once each
        var logoPending = false
        kit.onLogo = {
            if (!logoPending) {
                logoPending = true
                r.postDelayed({ logoPending = false; for (i in 0 until r.childCount) r.getChildAt(i).invalidate() }, if (kit.lowEnd) 120L else 0L)
            }
        }
        rv = r
        return r
    }

    fun update(items: List<Channel>, spec: RowSpec, epg: EpgIndex?, favs: Set<String>, rec: Set<String>, row: Int, active: Boolean,
               curBlocks: List<Blk>, bi: Int, viewH: Float) {
        vis = maxOf(1, (viewH / spec.rowH).toInt())
        adapter?.update(items, spec, epg, favs, rec, row, active, curBlocks, bi)
    }

    fun scrollTo(i: Int) { top = i.coerceAtLeast(0); lm?.scrollToPositionWithOffset(top, 0) }

    /** Scroll just enough for [row] to be on screen. (Worked out here, from the row height, so it does not depend on the list having been laid out yet.) */
    fun ensureVisible(row: Int) = scrollIntoView(row)

    private fun scrollIntoView(row: Int) {
        val t = if (row < top) row else if (row > top + vis - 1) row - (vis - 1) else top
        if (t != top) { top = t.coerceAtLeast(0); lm?.scrollToPositionWithOffset(top, 0) }
    }
}
