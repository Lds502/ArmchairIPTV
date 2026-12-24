import json, sys
sys.path.insert(0, "__WORK__")
from dopeiptv.providers import stalker as S
cases = json.load(open(sys.argv[1]))
def norm(v):
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, (list, set)): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    return v
def client(root):
    c = S.StalkerClient.__new__(S.StalkerClient)
    c._endpoint = root + "/portal.php"; c._endpoints = [c._endpoint]; c.server = root
    return c
out = []
for c in cases:
    fn, a = c["fn"], c["args"]
    try:
        if fn in ("portal_endpoints", "api_base", "normalize_mac", "strip_cmd", "archive_address", "archive_cmds", "pick_programme"): r = getattr(S, fn)(*a)
        elif fn == "direct_url": r = S._direct_url(*a)
        elif fn.startswith("st_"): r = getattr(S, "_" + fn[3:])(*a)
        elif fn in ("numbers", "b64", "utc_stamp", "expiry", "local", "hms", "container", "rating", "episode_key", "is_season", "is_episode", "archive_days", "archive_rows"): r = getattr(S, "_" + fn)(*a)
        elif fn == "categories":
            cl = client("http://h"); cl._call = lambda *x, **k: a[0]; r = cl._categories("itv", "get_genres")
        elif fn == "live_rows": r = client(a[0])._live_rows(a[1])
        elif fn == "title_rows": r = client(a[0])._title_rows(a[1], a[2], a[3])
        elif fn == "programmes":
            cl = client("http://h"); cl._find = lambda *x, **k: {"epg_channel_id": a[1]}; cl._LIVE_KEYS = ()
            r = cl._programmes(a[0], 1)
        elif fn == "series_info":
            cl = client(a[0]); tree = a[4]
            cl._find = lambda *x, **k: a[3]; cl._series_module = lambda: a[1]
            cl._drill = lambda module, movie_id, season_id="0", episode_id="0": [dict(x) for x in tree.get(season_id, [])]
            known = {}; cl._remember = lambda e: known.update(e)
            cl._episode_known = known
            r = {"result": cl.series_info(a[2]), "known": known}
        else: raise KeyError(fn)
        out.append({"ok": norm(r)})
    except Exception as e:
        out.append({"err": type(e).__name__})
print(json.dumps(out))
