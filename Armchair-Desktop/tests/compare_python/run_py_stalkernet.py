import hashlib, json, os, shutil, sys, types
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
from datetime import datetime
from dopeiptv.providers import client as C, stalker as S
from dopeiptv.core._lazy_requests import requests
from dopeiptv.i18n import LocalizedError
cases = json.load(open(sys.argv[1]))
BASE = "/tmp/cc_py_stnet"
wall = [0.0]; mono = [0.0]
import time as _rt
FT = types.SimpleNamespace(**{k: getattr(_rt, k) for k in dir(_rt) if not k.startswith("_")})
FT.time = lambda: wall[0]; FT.monotonic = lambda: mono[0]
C.time = FT; S.time = FT
class FD(datetime):
    @classmethod
    def now(cls, tz=None): return datetime.fromtimestamp(wall[0], tz)
S.datetime = FD
def norm(v):
    if isinstance(v, bytes): return v.hex()
    if isinstance(v, (set, frozenset, tuple, list)): return [norm(x) for x in v]
    if isinstance(v, dict): return {str(k): norm(x) for k, x in v.items()}
    return v
def ename(e):
    for n in ("Timeout", "ConnectionError", "HTTPError", "RequestException"):
        if isinstance(e, getattr(requests, n)): return n
    if isinstance(e, ValueError): return "ValueError"
    if isinstance(e, LocalizedError): return "LocalizedError:" + str(e)
    return type(e).__name__
class Resp:
    def __init__(s, status, content, enc): s.status_code = status; s.content = content; s.encoding = enc; s.headers = {"content-type": "?"}
    @property
    def text(s): return s.content.decode(s.encoding or "utf-8", errors="replace")
    def json(s, object_pairs_hook=None):
        if not s.encoding and s.content and len(s.content) > 3: return json.loads(s.content.decode("utf-8-sig"), object_pairs_hook=object_pairs_hook)
        return json.loads(s.text, object_pairs_hook=object_pairs_hook)
    def raise_for_status(s):
        if 400 <= s.status_code < 600:
            e = requests.HTTPError("%d Error" % s.status_code); e.response = s; raise e
def pick(routes, url, params):
    best = None; bs = -1
    for idx, r in enumerate(routes):
        if str(params.get("type")) != r["t"] or str(params.get("action")) != r["a"]: continue
        if r["ep"] and not url.endswith(r["ep"]): continue
        if any(k not in params or str(params[k]) != v for k, v in r["q"].items()): continue
        sc = len(r["q"]) * 2 + (1 if r["ep"] else 0)
        if sc > bs: best, bs = idx, sc
    return best
class Session:
    def __init__(s, routes, log, n): s.routes = routes; s.log = log; s.n = n; s.headers = {}; s.proxies = {}
    def get(s, url, params=None, timeout=None, headers=None):
        params = {k: v for k, v in (params or {}).items() if v is not None}
        q = "&".join("%s=%s" % (k, v) for k, v in params.items())
        h = "|".join("%s:%s" % kv for kv in (headers or {}).items())
        s.log.append("GET %s?%s t=%g,%g h=%s" % (url, q, timeout[0], timeout[1], h))
        i = pick(s.routes, url, params)
        if i is None: return Resp(404, b"", None)
        k = s.n.get(i, 0); s.n[i] = k + 1
        seq = s.routes[i]["seq"]; spec = seq[min(k, len(seq) - 1)]
        if "fail" in spec: raise getattr(requests, spec["fail"])("boom")
        body = json.dumps(spec["json"], ensure_ascii=False).encode("utf-8") if "json" in spec else spec.get("body", "").encode("utf-8")
        return Resp(spec.get("status", 200), body, spec.get("enc"))
def list_files(d):
    out = {}
    for root, _, files in os.walk(d):
        for f in files:
            p = os.path.join(root, f)
            out[os.path.relpath(p, d)] = [open(p, "rb").read().hex(), os.stat(p).st_mtime]
    return out
def fname(base, key):
    name = "\x1f".join("" if p is None else str(p) for p in key)
    return os.path.join(base[:-5] + ".d", hashlib.sha1(name.encode("utf-8")).hexdigest()[:24] + ".json")
out = []
for i, c in enumerate(cases):
    log = []; counts = {}
    wall[0] = c["wall0"]; mono[0] = c["mono0"]
    d = os.path.join(BASE, str(i)); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    cache = os.path.join(d, "lists_p.json") if c["use_cache"] else None
    if cache:
        for sd in c["seed"]:
            f = fname(cache, sd["key"]); os.makedirs(os.path.dirname(f), exist_ok=True)
            open(f, "wb").write(json.dumps(sd["data"]).encode()); os.utime(f, (sd["mtime"], sd["mtime"]))
    sess_headers = []
    def new():
        cl = S.StalkerClient(c["server"], c["mac"], cache_path=cache)
        sess_headers.append(dict(cl.session.headers))
        cl.session = Session(c["routes"], log, counts)
        return cl
    cl = new()
    res = []
    def rid(rows, k): return rows[k % len(rows)]["stream_id"] if rows else 0
    def sid(rows, k): return rows[k % len(rows)]["series_id"] if rows else 0
    def span(a):
        start = c["wall0"] + a[2]
        return start, (None if a[3] == "none" else start + 3600 if a[3] == "plus" else start - 10)
    for op in c["ops"]:
        m, a = op[0], op[1:]
        try:
            if m == "advance": mono[0] += a[0]; wall[0] += a[1]; r = None
            elif m == "reopen": cl = new(); r = None
            elif m == "get_refetch": r = cl._refetch_after
            elif m == "live_url_n": r = cl.live_url(rid(cl.live_streams(None), a[0]))
            elif m == "vod_url_n": r = cl.vod_url(rid(cl.vod_streams(None), a[0]))
            elif m == "vod_info_n": r = cl.vod_info(rid(cl.vod_streams(None), a[0]))
            elif m == "series_info_n": r = cl.series_info(sid(cl.series_list(None), a[0]))
            elif m == "episode_url_n":
                si = cl.series_info(sid(cl.series_list(None), a[0]))
                eps = [e for v in si["episodes"].values() for e in v]
                r = cl.episode_url(eps[a[1] % len(eps)]["id"] if eps else 0)
            elif m == "forget_link_n": cl.forget_link(rid(cl.live_streams(None), a[0])); r = None
            elif m == "link_ready_n": r = cl.link_ready(a[0], rid(cl.live_streams(None), a[1]))
            elif m == "short_epg_n": r = cl.short_epg(rid(cl.live_streams(None), a[0]), a[1])
            elif m == "epg_table_n": r = cl.epg_table(rid(cl.live_streams(None), a[0]))
            elif m == "archive_table_n": r = cl.archive_table(rid(cl.live_streams(None), a[0]), a[1])
            elif m == "archive_link_n":
                st, sp = span(op); r = cl.archive_link(rid(cl.live_streams(None), a[0]), st, sp)
            elif m == "archive_programme_n":
                st, sp = span(op); r = cl.archive_programme(rid(cl.live_streams(None), a[0]), st, sp)
            elif m == "timeshift_n": r = cl.timeshift_urls(rid(cl.live_streams(None), a[0]), datetime(2023, 1, 1), 60)
            elif m == "clear_list_cache": cl.clear_list_cache(); r = None
            else: r = getattr(cl, m)(*a)
            res.append({"ok": norm(r)})
        except Exception as e:
            res.append({"err": ename(e)})
    out.append({"res": res, "calls": log, "files": list_files(d), "max": cl.max_connections, "headers": sess_headers})
print(json.dumps(out))
