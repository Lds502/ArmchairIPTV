import json, sys
sys.path.insert(0, "__WORK__")
from PyQt6.QtCore import QSettings
from dopeiptv.core import stores
cases = json.load(open(sys.argv[1]))
def norm(v):
    if isinstance(v, (set, frozenset)): return sorted(norm(x) for x in v)
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {str(k): norm(x) for k, x in v.items()}
    return v
def state(d):
    out = {}
    for k in ("trakt_watched_cache", "trakt_watchlist_cache", "followed_series", "followed_series_p1"):
        if k in d:
            try:
                j = json.loads(d[k])
                if isinstance(j, dict) and isinstance(j.get("last_sync_at"), (int, float)) and not isinstance(j["last_sync_at"], bool) and j["last_sync_at"] > 1000000000: j["last_sync_at"] = 1
                out[k] = j
            except Exception: out[k] = d[k]
    return out
def mk(c, s):
    if c["s"] == "watched": return stores.WatchedStore(s)
    if c["s"] == "watchlist": return stores.WatchlistStore(s)
    return stores.FollowedSeriesStore(s, c.get("pl"))
out = []
for c in cases:
    res = []
    if c["s"] == "rows":
        try: res.append({"ok": stores.episode_rows(c["ops"][0][1])})
        except Exception as e: res.append({"err": type(e).__name__})
        out.append(res); continue
    init = {}
    if c["init"] is not None:
        init = {"trakt_watched_cache": c["init"]} if c["s"] == "watched" else {"trakt_watchlist_cache": c["init"]} if c["s"] == "watchlist" else {("followed_series_p1" if c.get("pl") else "followed_series"): c["init"]}
    s = QSettings(init)
    try: st = mk(c, s)
    except Exception as e:
        out.append([{"err": type(e).__name__}]); continue
    for op in c["ops"]:
        m, a = op[0], op[1:]
        try:
            if m == "new": st = mk(c, s); r = None
            elif c["s"] == "watched" and m == "replace":
                movies, shows, mt, stt = a
                r = st.replace(movies, {sid: pairs for sid, pairs in shows}, None if mt is None else {k: v for k, v in mt}, None if stt is None else {k: v for k, v in stt})
            elif c["s"] == "watched" and m == "episodes_for": r = sorted(st.episodes_for(a[0]))
            elif c["s"] == "followed" and m == "update_rows": r = st.update_rows(a[0], a[1], a[2])
            else: r = getattr(st, m)(*a)
            res.append({"ok": norm(r)})
        except Exception as e:
            res.append({"err": type(e).__name__})
        res[-1]["state"] = state(s.d)
    out.append(res)
json.dump(out, sys.stdout, ensure_ascii=False)
