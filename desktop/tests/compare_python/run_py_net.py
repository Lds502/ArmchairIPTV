import hashlib, json, os, shutil, sys, types
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
from datetime import datetime
from dopeiptv.providers import client as C
from dopeiptv.core._lazy_requests import requests
from dopeiptv.i18n import LocalizedError
cases = json.load(open(sys.argv[1]))
BASE = "/tmp/cc_py_net"
wall = [0.0]; mono = [0.0]
C.time = types.SimpleNamespace(time=lambda: wall[0], monotonic=lambda: mono[0])
def norm(v):
    if isinstance(v, bytes): return v.hex()
    if isinstance(v, (set, frozenset, tuple)): return [norm(x) for x in v]
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {str(k): norm(x) for k, x in v.items()}
    return v
def ename(e):
    for n in ("Timeout", "ConnectionError", "HTTPError", "RequestException"):
        if isinstance(e, getattr(requests, n)): return n
    if isinstance(e, ValueError): return "ValueError"
    if isinstance(e, LocalizedError): return "LocalizedError:" + str(e)
    return type(e).__name__
class Resp:
    def __init__(s, status, content, enc, ctype): s.status_code = status; s.content = content; s.encoding = enc; s.headers = {"content-type": ctype or "?"}
    @property
    def text(s): return s.content.decode(s.encoding or "utf-8", errors="replace")
    def json(s, object_pairs_hook=None):
        if not s.encoding and s.content and len(s.content) > 3: return json.loads(s.content.decode("utf-8-sig"), object_pairs_hook=object_pairs_hook)
        return json.loads(s.text, object_pairs_hook=object_pairs_hook)
    def raise_for_status(s):
        if 400 <= s.status_code < 600: raise requests.HTTPError("%d Error" % s.status_code)
def body_of(spec):
    if spec.get("kind") == "json": return json.dumps(spec["value"], ensure_ascii=False).encode("utf-8")
    return spec.get("body", "").encode("utf-8")
class Session:
    def __init__(s, routes, log, m3u=False): s.routes = routes; s.log = log; s.n = {}; s.headers = {}; s.m3u = m3u
    def get(s, url, params=None, timeout=None):
        q = "&".join("%s=%s" % (k, v) for k, v in (params or {}).items() if v is not None)
        s.log.append("GET %s?%s t=%s" % (url, q, timeout))
        if s.m3u: key = "m3u"; lst = s.routes
        else:
            key = "xmltv" if url.endswith("xmltv.php") else ((params or {}).get("action") or "authenticate")
            lst = s.routes[key]
        i = s.n.get(key, 0); s.n[key] = i + 1
        spec = lst[min(i, len(lst) - 1)]
        if "fail" in spec: raise getattr(requests, spec["fail"])("boom")
        if s.m3u: return Resp(spec["status"], s.m3u_body if not spec.get("empty") else b"", spec.get("enc"), None)
        return Resp(spec["status"], body_of(spec), spec.get("enc"), spec.get("ctype"))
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
    log = []
    wall[0] = c["wall0"]; mono[0] = c["mono0"]
    d = os.path.join(BASE, str(i)); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    res = []
    if c["kind"] == "xtream":
        cache = os.path.join(d, "lists_p.json") if c["use_cache"] else None
        if cache:
            for sd in c["seed"]:
                f = fname(cache, sd["key"]); os.makedirs(os.path.dirname(f), exist_ok=True)
                open(f, "wb").write(json.dumps(sd["data"]).encode()); os.utime(f, (sd["mtime"], sd["mtime"]))
            if c["single"]:
                open(cache, "w").write(c["single"]["text"]); os.utime(cache, (c["single"]["mtime"], c["single"]["mtime"]))
        cl = C.XtreamClient(c["server"], c["user"], c["pass"], cache_path=cache)
        cl.session = Session(c["routes"], log)
    else:
        mp = "/tmp/cc_m3u/%d.m3u" % i
        os.makedirs("/tmp/cc_m3u", exist_ok=True)
        if c["mode"] == "file": open(mp, "wb").write(c["text"].encode("utf-8"))
        elif c["mode"] == "file_cp1252": open(mp, "wb").write(c["latin_text"].encode("cp1252"))
        elif os.path.exists(mp): os.unlink(mp)
        url = {"http": "http://m3u.example/list.m3u", "http_latin": "http://m3u.example/list.m3u", "file": "file://" + mp, "file_cp1252": "file://" + mp, "badfile": "file:///tmp/cc_m3u/missing%d.m3u" % i}[c["mode"]]
        cl = C.M3UClient(url)
        routes = [dict(r, enc="iso-8859-1" if c["mode"] == "http_latin" else None) for r in c["routes"]]
        cl.session = Session(routes, log, m3u=True)
        cl.session.m3u_body = (c["latin_text"] if c["mode"] == "http_latin" else c["text"]).encode("latin-1" if c["mode"] == "http_latin" else "utf-8")
    for op in c["ops"]:
        m, a = op[0], op[1:]
        try:
            if m == "advance_wall": wall[0] += a[0]; r = None
            elif m == "advance_mono": mono[0] += a[0]; r = None
            elif m == "refetch_after": r = cl._refetch_after
            elif m == "epg_url": r = cl.epg_url
            elif m == "change_server": cl.server = "" if a[0] == "empty" else cl.server; r = None
            elif m == "timeshift_urls": r = cl.timeshift_urls(a[0], datetime(*a[1]), a[2])
            elif m in ("vod_url", "episode_url"): r = getattr(cl, m)(a[0], a[1] or None)
            elif m == "live_url": r = cl.live_url(a[0], a[1]) if len(a) > 1 else cl.live_url(a[0])
            elif m == "clear_list_cache": cl.clear_list_cache(); r = None
            else: r = getattr(cl, m)(*a)
            res.append({"ok": norm(r)})
        except Exception as e:
            res.append({"err": ename(e)})
    out.append({"res": res, "calls": log, "files": list_files(d), "max": getattr(cl, "max_connections", None)})
print(json.dumps(out))
