import base64, gzip, hashlib, json, logging, os, shutil, sys, types
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
import time as _rt
from datetime import datetime
from pathlib import Path
from dopeiptv.providers import epg_real as E
sys.modules["dopeiptv.providers.epg"] = E
sys.modules["gcwatch"] = types.SimpleNamespace(freeze=lambda *a, **k: None)
import backend as B
cases = json.load(open(sys.argv[1]))
W0 = 1790000000
wall = [0.0]; mono = [0.0]
FT = types.SimpleNamespace(**{k: getattr(_rt, k) for k in dir(_rt) if not k.startswith("_")})
FT.time = lambda: wall[0]; FT.monotonic = lambda: mono[0]
E.time = FT; B.time = FT
class FD(datetime):
    @classmethod
    def now(cls, tz=None): return datetime.fromtimestamp(wall[0], tz)
E.datetime = FD
class HTTPError(Exception): pass
class World:
    def __init__(s, c, log): s.feeds = c["feeds"]; s.log = log
    def find(s, url):
        return s.feeds.get(url) or s.feeds.get(url.split("?")[0])
class Resp:
    def __init__(s, f):
        s.f = f; s.status_code = f["status"]; s.content = base64.b64decode(f["body"])
        n = {"len": len(s.content), "none": 0, "small": len(s.content) // 3 + 1}[f["cl"]]
        s.headers = {"content-length": str(n)} if n else {}
    def raise_for_status(s):
        if s.status_code >= 400: raise HTTPError("%d" % s.status_code)
    def iter_content(s, n):
        for i in range(0, len(s.content), n):
            mono[0] += s.f["dt"]
            yield s.content[i:i + n]
def do_get(world, url, params, timeout):
    q = "&".join("%s=%s" % kv for kv in (params or {}).items())
    world.log.append("GET %s?%s t=%g,%g" % (url, q, timeout[0], timeout[1]))
    f = world.find(url)
    if f is None: return Resp({"body": "", "status": 404, "cl": "none", "dt": 0})
    if f.get("fail"): raise ConnectionError(f["fail"])
    return Resp(f)
class Requests:
    HTTPError = HTTPError
    def __init__(s, world): s.world = world
    def get(s, url, params=None, stream=False, timeout=None): return do_get(s.world, url, params, timeout)
class Session:
    def __init__(s, world): s.world = world
    def get(s, url, params=None, stream=False, timeout=None): return do_get(s.world, url, params, timeout)
class Client: pass
def make_client(c, world, own_body):
    k = c["kind"]; cl = Client()
    if k == "box":
        cl.epg_url = ""
        def _ensure(): world.log.append("prepare")
        cl._ensure = _ensure
        def own_guide(progress=None):
            world.log.append("own")
            if c.get("own_fail"): raise RuntimeError("boom")
            if progress: progress(50)
            return base64.b64decode(own_body) if own_body else b""
        cl.own_guide = own_guide
    elif k in ("m3u", "nourl"):
        cl.epg_url = c["epg_before"] if k == "m3u" else ""
        def _ensure():
            world.log.append("prepare")
            if k == "m3u": cl.epg_url = c["state"]["epg"]
        cl._ensure = _ensure
    elif k == "xtream":
        cl.server = c["server"]; cl.username = c["user"]; cl.password = c["pw"]; cl.session = Session(world)
    return cl
msgs = []
class H(logging.Handler):
    def emit(s, rec): msgs.append(rec.getMessage())
E.log.addHandler(H()); E.log.setLevel(logging.INFO); E.log.propagate = False
def norm_msg(m):
    if m.startswith("EPG download failed"): return "EPG download failed"
    if m.startswith("EPG source"): return m.split(" failed")[0] + " failed"
    return m
def summary(g):
    out = []
    for cid, s in g._by_id.items():
        h = hashlib.sha1(("\x01".join(s[2]) + "\x02" + "\x01".join(s[3])).encode()).hexdigest()
        out.append([cid, len(s[0]), s[0][0] if len(s[0]) else None, s[1][-1] if len(s[1]) else None, h])
    return {"by_id": out, "by_name": sorted(g._by_name.items())}
def listing(d, seen):
    out = {}
    for f in sorted(os.listdir(d)):
        p = os.path.join(d, f)
        if os.path.isdir(p): out[f] = "dir:" + ",".join(sorted(os.listdir(p))); continue
        m = os.stat(p).st_mtime
        if seen.get(f) != m: os.utime(p, (wall[0], wall[0])); seen[f] = wall[0]; m = wall[0]
        name = f[:-4] + ".idx" if f.endswith(".pkl") else f
        raw = open(p, "rb").read()
        if name.endswith(".idx"): out[name] = ["idx", round(m)]
        elif name.endswith(".xml"):
            if raw[:2] == b"\x1f\x8b":
                try: v = "gz:" + hashlib.sha1(E.gunzip_gently(raw)).hexdigest()
                except Exception: v = "gz-bad"
            else: v = "plain:" + hashlib.sha1(raw).hexdigest()
            out[name] = [v, round(m)]
        else: out[name] = [hashlib.sha1(raw).hexdigest(), round(m)]
    return out
PLAIN = "<tv><channel id=\"ch0.tv\"><display-name>BBC One</display-name></channel><programme start=\"%s +0000\" stop=\"%s +0000\" channel=\"ch0.tv\"><title>Plain</title></programme></tv>"
out = []
for n, c in enumerate(cases):
    d = "/tmp/cc_epg_py/s%d" % n
    shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    os.environ["ARM_EPG_CACHE"] = d
    wall[0] = float(W0); mono[0] = 1000.0
    msgs.clear()
    wlog = []; prog = []
    world = World(c, wlog)
    E.requests = Requests(world)
    c["state"] = {"epg": c["epg_after"]}
    B.GUIDE_KEEP_DAYS = c["keep"]; B.GUIDE_STORE_DESC = c["desc"]; B.GUIDE_EXTRA = c["extra"]
    seen = {}
    res = []
    def build():
        client = make_client(c, world, c["own"])
        g = B._xmltv_for(client, c["pid"], {"epg_url": c["custom"]} if c["custom"] else None)
        g.PARSE_ELSEWHERE = False
        g.progress_cb = lambda p: prog.append(p)
        return g, client
    g, client = build()
    items = c["items"]
    cache = Path(d) / ("epg_%s.xml" % c["pid"]); idx = Path(d) / ("epg_%s.xml.pkl" % c["pid"])
    for op in c["ops"]:
        o = op["op"]; r = None
        W = wall[0]
        if o == "ensure": r = g.ensure_loaded(op["force"])
        elif o == "advance": wall[0] += op["dt"]; mono[0] += op["dt"]
        elif o == "listings": r = g.listings_for(items[op["item"]], op["limit"])
        elif o == "now_for": r = g.now_for(items[op["item"]])
        elif o == "current": r = g.current_programme(items[op["item"]])
        elif o == "programmes_in":
            k = op["keep"]; r = g.programmes_in(items[op["item"]], W + op["lo"], W + op["hi"], (lambda t, k=k: k in t) if k else None)
        elif o == "past": r = g.past_programmes(items[op["item"]], op["days"])
        elif o == "search": r = g.search([items[i] for i in op["items"]], op["q"], W + op["lo"], W + op["hi"], op["limit"])
        elif o == "runs_out": r = g.runs_out_soon(None if op["at"] is None else W + op["at"])
        elif o == "stale": r = g.stale(None if op["at"] is None else W + op["at"])
        elif o == "restart": g, client = build()
        elif o == "clear": g.clear_cache()
        elif o == "settings": B.GUIDE_KEEP_DAYS = op["keep"]; B.GUIDE_STORE_DESC = op["desc"]; B.GUIDE_EXTRA = op["extra"]
        elif o == "index":
            if idx.exists():
                raw = idx.read_bytes()
                if op["do"] == "delete": idx.unlink()
                elif op["do"] == "corrupt": idx.write_bytes(b"garbage" * 5)
                elif op["do"] == "truncate": idx.write_bytes(raw[:len(raw) // 2])
                else:
                    t = cache.stat().st_mtime - 5 if cache.exists() else W - 5
                    os.utime(idx, (t, t)); seen[idx.name] = t
        elif o == "cache":
            do = op["do"]
            if do == "delete":
                if cache.exists(): cache.unlink()
            elif do == "corrupt": cache.write_bytes(b"\x1f\x8b" + b"junk" * 5)
            elif do == "plain": cache.write_bytes((PLAIN % (datetime.utcfromtimestamp(W - 3600).strftime("%Y%m%d%H%M%S"), datetime.utcfromtimestamp(W + 3600).strftime("%Y%m%d%H%M%S"))).encode())
            elif do == "empty": cache.write_bytes(b"")
            elif do == "newer":
                if cache.exists(): os.utime(cache, (W + 100, W + 100)); seen[cache.name] = W + 100
        elif o == "feed": c["feeds"][op["url"]] = op["spec"]
        elif o == "prune":
            for nm in ("epg_zz.xml", "epg_zz.xml.pkl", "epg_qq.xml", "epg_qq.xml.pkl", "epg_x.xml.part", "lists_zz.json", "lists_p1.json", "other.txt"):
                (Path(d) / nm).write_bytes(b"x")
            (Path(d) / "lists_zz.d").mkdir(exist_ok=True); (Path(d) / "lists_zz.d" / "f").write_bytes(b"x")
            r = E.prune_epg_caches(op["keep"] + ["qq"])
        elif o == "url": r = g._effective_url()
        elif o == "epg":
            c["state"]["epg"] = op["url"]
            if c["kind"] == "m3u": client.epg_url = op["url"]
        res.append({"op": o, "r": r, "loaded": g._loaded, "failed": g._failed, "ends": g._ends_at, "last_try": g._last_try, "sum": summary(g), "files": listing(d, seen)})
    out.append({"ops": res, "log": wlog, "progress": prog, "msgs": [norm_msg(m) for m in msgs]})
print(json.dumps(out))
