import json, os, shutil, sys, types
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
from dopeiptv.providers import boxes as B, enigma2 as E, tvheadend as T, hdhomerun as H
from dopeiptv.core._lazy_requests import requests
from dopeiptv.i18n import LocalizedError
cases = json.load(open(sys.argv[1]))
mono = [0.0]
B.time = types.SimpleNamespace(monotonic=lambda: mono[0], time=lambda: mono[0])
def norm(v):
    if isinstance(v, bytes): return v.hex()
    if isinstance(v, (set, frozenset, tuple, list)): return [norm(x) for x in v]
    if isinstance(v, dict): return {str(k): norm(x) for k, x in v.items()}
    return v
def ename(e):
    for n in ("Timeout", "ConnectionError", "HTTPError", "RequestException"):
        if isinstance(e, getattr(requests, n)): return n
    if isinstance(e, LocalizedError): return "LocalizedError:" + str(e)
    if isinstance(e, ValueError): return "ValueError"
    if type(e).__name__ == "ParseError": return "XmlParseError"
    return type(e).__name__
class Resp:
    def __init__(s, status, content, headers): s.status_code = status; s.content = content; s.headers = headers; s.encoding = None
    @property
    def text(s): return s.content.decode(s.encoding or "utf-8", errors="replace")
    def json(s, object_pairs_hook=None):
        if not s.encoding and s.content and len(s.content) > 3: return json.loads(s.content.decode("utf-8-sig"), object_pairs_hook=object_pairs_hook)
        return json.loads(s.text, object_pairs_hook=object_pairs_hook)
    def raise_for_status(s):
        if 400 <= s.status_code < 600:
            e = requests.HTTPError("%d Error" % s.status_code); e.response = s; raise e
class Session:
    def __init__(s, c, log): s.c = c; s.log = log; s.n = {}; s.headers = {}; s.proxies = {}
    def _go(s, method, url, params, form, auth, timeout):
        q = "&".join("%s=%s" % (k, v) for k, v in (params or {}).items())
        f = "&".join("%s=%s" % (k, v) for k, v in (form or {}).items())
        a = "None" if auth is None else ("digest" if isinstance(auth, requests.auth.HTTPDigestAuth) else "basic")
        s.log.append("%s %s?%s form=%s auth=%s t=%g,%g" % (method, url, q, f, a, timeout[0], timeout[1]))
        guide = url.startswith("https://api.hdhomerun.com")
        path = url if guide else "/" + url.split("://", 1)[1].split("/", 1)[1] if "/" in url.split("://", 1)[1] else "/"
        first = next(iter((params or {}).values()), None)
        if first is None: first = next(iter((form or {}).values()), None)
        key = path + "|" + str(first) if first is not None and (path + "|" + str(first)) in s.c["routes"] else path
        lst = s.c["routes"].get(key)
        if lst is None: return Resp(404, b"", {})
        i = s.n.get(key, 0); s.n[key] = i + 1
        spec = lst[min(i, len(lst) - 1)]
        need = s.c["need"]
        if need and not guide:
            ok = auth is not None and a == need and auth.user == "bob" and auth.password == s.c["pw"]
            if not ok: return Resp(401, b"", {"WWW-Authenticate": ("Digest realm=\"x\", nonce=\"n\"" if need == "digest" else "Basic realm=\"x\"")})
        if "fail" in spec: raise getattr(requests, spec["fail"])("boom")
        body = json.dumps(spec["json"], ensure_ascii=False).encode("utf-8") if "json" in spec else spec.get("body", "").encode("utf-8")
        return Resp(spec.get("status", 200), body, {})
    def get(s, url, params=None, auth=None, timeout=None): return s._go("GET", url, params, None, auth, timeout)
    def post(s, url, data=None, auth=None, timeout=None): return s._go("POST", url, None, data, auth, timeout)
out = []
for c in cases:
    mono[0] = c["mono0"]; log = []
    cls = {"tvheadend": T.TvheadendClient, "enigma2": E.Enigma2Client, "hdhomerun": H.HDHomeRunClient}[c["kind"]]
    cl = cls(c["server"], c["user"], c["pw"], c["options"]); cl.session = Session(c, log)
    res = []
    def rowid(rows, k):
        if not rows: return 0
        return rows[k % len(rows)]["stream_id"] if isinstance(k, int) else 0
    for op in c["ops"]:
        m, a = op[0], op[1:]
        try:
            if m == "advance_mono": mono[0] += a[0]; r = None
            elif m == "live_url_n": r = cl.live_url(rowid(cl.live_streams(None), a[0]) if isinstance(a[0], int) else a[0])
            elif m == "vod_url_n": r = cl.vod_url(rowid(cl.vod_streams(None), a[0]) if isinstance(a[0], int) else a[0])
            elif m == "vod_info_n": r = cl.vod_info(rowid(cl.vod_streams(None), a[0]) if isinstance(a[0], int) else a[0])
            elif m == "add_timer_n": r = cl.add_timer(rowid(cl.live_streams(None), a[0]), 1700000000.7, 1700003600.2, "T", "d")
            elif m == "zap_n": r = cl.zap(rowid(cl.live_streams(None), a[0]))
            elif m == "power": r = cl.power(a[0])
            elif m == "link_ready": r = cl.link_ready("live", 0)
            elif m == "xmltv": r = cl.xmltv()
            elif m == "clear_list_cache": cl.clear_list_cache(); r = None
            else: r = getattr(cl, m)(*a)
            res.append({"ok": norm(r)})
        except Exception as e:
            res.append({"err": ename(e)})
    out.append({"res": res, "calls": log})
print(json.dumps(out, ensure_ascii=False))
