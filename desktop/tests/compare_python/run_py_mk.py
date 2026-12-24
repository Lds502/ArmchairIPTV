import json, sys, os, types
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
from datetime import datetime
from dopeiptv.providers import client as C
from dopeiptv.core import nerd as NE, channel_numbers as CN
from dopeiptv.core._lazy_requests import requests
from dopeiptv.i18n import LocalizedError
cases = json.load(open(sys.argv[1]))
class Store:
    def __init__(self, d=None): self.d = dict(d or {})
    def value(self, k, default=None): return self.d.get(k, default)
    def setValue(self, k, v): self.d[k] = v
def ename(e):
    if isinstance(e, ValueError): return "ValueError"
    if isinstance(e, LocalizedError): return "LocalizedError"
    if isinstance(e, (KeyError,)): return "KeyError"
    return type(e).__name__
class Resp:
    def __init__(s, status, content, enc): s.status_code = status; s.content = content; s.encoding = enc; s.headers = {}
    @property
    def text(s): return s.content.decode(s.encoding or "utf-8", errors="replace")
    def json(s, object_pairs_hook=None): return json.loads(s.text, object_pairs_hook=object_pairs_hook)
    def raise_for_status(s):
        if 400 <= s.status_code < 600: raise requests.HTTPError("%d" % s.status_code)
def attach(sess, c, log):
    def get(url, params=None, timeout=None):
        q = "&".join("%s=%s" % (k, v) for k, v in (params or {}).items() if v is not None)
        log.append("GET %s?%s" % (url, q))
        if c["kind"] == "m3u": return Resp(200, c["m3u"].encode(), None)
        key = "xmltv" if url.endswith("xmltv.php") else ((params or {}).get("action") or "authenticate")
        spec = c["routes"][key][0]
        return Resp(spec["status"], json.dumps(spec["value"], ensure_ascii=False).encode("utf-8"), None)
    sess.get = get
out = []
import shutil
for c in cases:
    shutil.rmtree('/tmp/cc_epg_py', ignore_errors=True)
    NE.install(Store(c["settings"]))
    log = []; res = []; sess_info = None
    try:
        if c["kind"] == "demo": cl = C.DemoClient()
        else: cl = C.make_client(c["playlist"])
        s = getattr(cl, "session", None)
        if s is not None and c["kind"] != "demo":
            sess_info = {"headers": dict(s.headers), "proxies": dict(s.proxies)}
            attach(s, c, log)
    except Exception as e:
        out.append({"res": [{"err": ename(e)}], "session": None, "calls": []}); continue
    for op in c["ops"]:
        m, a = op[0], op[1:]
        try:
            if m == "timeshift_urls": r = cl.timeshift_urls(a[0], datetime(*a[1]), a[2])
            elif m in ("vod_url", "episode_url"): r = getattr(cl, m)(a[0], a[1])
            elif m == "live_url": r = cl.live_url(a[0], a[1]) if a[1] else cl.live_url(a[0], "")
            else: r = getattr(cl, m)(*a)
            res.append({"ok": r})
        except Exception as e:
            res.append({"err": ename(e)})
    out.append({"res": res, "session": sess_info, "calls": log})
print(json.dumps(out, ensure_ascii=False))
