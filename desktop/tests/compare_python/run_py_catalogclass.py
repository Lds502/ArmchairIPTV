import json, sys, types
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
from PyQt6.QtCore import QSettings
import backend as B
from dopeiptv.core import stores
cases = json.load(open(sys.argv[1]))
clk = [0.0]
B.time = types.SimpleNamespace(time=lambda: clk[0])
def rep(v): return "*" if v is None else str(v)
def norm(v):
    if isinstance(v, (set, frozenset)): return sorted((norm(x) for x in v), key=json.dumps)
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {str(k): norm(x) for k, x in v.items()}
    return v
class Fake:
    def __init__(s, d, log): object.__setattr__(s, "d", d); object.__setattr__(s, "log", log); object.__setattr__(s, "after", False)
    def __setattr__(s, k, v):
        if k == "_refetch_after":
            s.log.append("refetch=%r" % float(v)); object.__setattr__(s, "after", True)
        else: object.__setattr__(s, k, v)
    def _c(s, name, arg=None, show=True):
        s.log.append(name + "(" + (rep(arg) if show else "") + ")")
        if name in s.d["fail"]: raise RuntimeError("boom")
    def _filter(s, rows, cat):
        if not isinstance(rows, list): return rows
        if cat is None or cat == "": return rows
        return [r for r in rows if isinstance(r, dict) and str(r.get("category_id") or "") == str(cat)]
    def live_categories(s): s._c("live_categories", show=False); return s.d["live_categories"]
    def live_streams(s, cat): s._c("live_streams", cat); return s._filter(s.d["live_streams"], cat) if cat is not None else s.d["live_streams"]
    def vod_categories(s):
        s._c("vod_categories", show=False)
        return s.d["vod_categories_after"] if s.after and "vod_categories_after" in s.d else s.d["vod_categories"]
    def series_categories(s): s._c("series_categories", show=False); return s.d["series_categories"]
    def vod_streams(s, cat): s._c("vod_streams", cat); return s._filter(s.d["vod_streams"], cat)
    def series_list(s, cat): s._c("series_list", cat); return s._filter(s.d["series_list"], cat)
    def vod_info(s, i): s._c("vod_info", i); return s.d["vod_info"].get(str(i), {})
    def series_info(s, i): s._c("series_info", i); return s.d["series_info"].get(str(i), {})
    def live_url(s, i, fmt=None): s.log.append("live_url(%s,%s)" % (rep(i), fmt or "ts")); return "http://h/live/%s.%s" % (i, fmt or "ts")
    def vod_url(s, i, ext=None): return "http://h/movie/%s.%s" % (i, "-" if ext is None else ext)
    def episode_url(s, i, ext=None): return "http://h/series/%s.%s" % (i, "-" if ext is None else ext)
class Saved:
    def __init__(s, d, log): s.d = d; s.log = log
    def shared(s, m): s.log.append("shared(%s)" % m); return s.d.get("saved_" + m)
def resolve(a):
    if isinstance(a, dict) and list(a) == ["$chan"]: return B._chan(a["$chan"])
    return a
def state(d):
    out = {}
    for k in ("favorites", "history", "movie_favorites", "series_favorites"):
        if k in d:
            try:
                j = json.loads(d[k])
                if k == "history":
                    for e in j: e.pop("_watched_at", None)
                out[k] = j
            except Exception: out[k] = d[k]
    return out
out = []
for c in cases:
    log, notes = [], []
    s = QSettings(c["init"])
    fav = None if c["nofavs"] else stores.FavoriteStore(s, "favorites")
    hist = None if c["nohist"] else stores.HistoryStore(s, "history")
    clk[0] = c["t0"]
    fk = Fake(c["data"], log)
    cat = B.Catalog(fk, fav, hist)
    if not c["nomovie"]:
        cat.movie_favs = stores.FavoriteStore(s, "movie_favorites", id_key="stream_id")
        cat.series_favs = stores.FavoriteStore(s, "series_favorites", id_key="series_id")
    if c["data"].get("saved"): cat.saved = Saved(c["data"], log)
    cat.note = notes.append
    res = []
    for op in c["ops"]:
        m, a = op[0], [resolve(x) for x in op[1:]]
        try:
            if m == "advance": clk[0] += a[0]; r = None
            elif m == "set": setattr(cat, a[0], a[1]); r = None
            elif m == "live_index": r = [[n, ch] for n, ch in cat.live_index()]
            elif m == "trailers": r = cat.trailers
            elif m == "last_played": r = cat.last_played()
            elif m == "library_check":
                n0 = len(log)
                try: r = cat.library_check()
                finally: log[n0:] = sorted(log[n0:])      # the checks run side by side: their order is not fixed
            else: r = getattr(cat, m)(*a)
            res.append({"ok": norm(r)})
        except Exception as e:
            res.append({"err": type(e).__name__})
    out.append({"res": res, "state": state(s.d), "calls": log, "notes": notes,
                "trailers": norm({str(k): v for k, v in cat.trailers.items()}), "empty_note": getattr(cat, "empty_note", None)})
print(json.dumps(out))
