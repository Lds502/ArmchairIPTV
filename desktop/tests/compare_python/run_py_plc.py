import gzip, json, os, shutil, sys, re
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
import playlistcache as pc
from dopeiptv.core._lazy_requests import requests
cases = json.load(open(sys.argv[1]))
BASE = "/tmp/cc_py_plc"
def ename(e):
    for n in ("Timeout", "ConnectionError", "HTTPError", "RequestException"):
        if isinstance(e, getattr(requests, n)): return n
    if isinstance(e, ValueError): return "ValueError"
    return type(e).__name__
class Inner:
    def __init__(s, case, log): s.c = case; s.log = log; s.n = {}
    def _go(s, method, arg, key):
        s.log.append("%s(%s)" % (method, json.dumps(arg)))
        lst = s.c["routes"].get(key)
        i = s.n.get(key, 0); s.n[key] = i + 1
        spec = lst[min(i, len(lst) - 1)] if lst else {"table": True}
        if "fail" in spec:
            if spec["fail"] == "ValueError": raise ValueError("boom")
            raise getattr(requests, spec["fail"])("boom")
        if "value" in spec: return spec["value"]
        t = s.c["table"][method]
        if t is None: return None
        if method.endswith("categories") or arg in (None, ""): return [dict(r) for r in t]
        return [dict(r) for r in t if str(r.get("category_id")) == str(arg)]
    def live_categories(s): return s._go("live_categories", None, "live_categories|null")
    def vod_categories(s): return s._go("vod_categories", None, "vod_categories|null")
    def series_categories(s): return s._go("series_categories", None, "series_categories|null")
    def live_streams(s, c=None): return s._go("live_streams", c, "live_streams|" + json.dumps(c))
    def vod_streams(s, c=""): return s._go("vod_streams", c, "vod_streams|" + json.dumps(c))
    def series_list(s, c=""): return s._go("series_list", c, "series_list|" + json.dumps(c))
    def vod_info(s, i): s.log.append("vod_info"); return {"i": i}
    def series_info(s, i): s.log.append("series_info"); return {"i": i}
    def short_epg(s, i, n=4): s.log.append("short_epg"); return [i, n]
    def epg_table(s, i): s.log.append("epg_table"); return [i]
    def live_url(s, i, f="ts"): s.log.append("live_url"); return "u/%s/%s" % (i, f)
def files_of(d):
    out = {}
    for root, _, fs in os.walk(d):
        for f in fs:
            p = os.path.join(root, f); b = open(p, "rb").read()
            try:
                if not b: raise ValueError
                z = gzip.decompress(b)
                try: out[os.path.relpath(p, d)] = z.decode("utf-8")
                except UnicodeDecodeError: out[os.path.relpath(p, d)] = "RAWD:" + z.hex()
            except Exception: out[os.path.relpath(p, d)] = "BADGZ" if b[:2] == b"\x1f\x8b" else "RAW:" + b.hex()
    return out
out = []
for i, c in enumerate(cases):
    d = "%s/%d" % (BASE, i); shutil.rmtree(d, ignore_errors=True); os.makedirs(d); folder = d + "/src"; os.makedirs(folder)
    for sd in c["seeds"]:
        p = folder + "/" + sd["file"]
        if sd["how"] == "gz": open(p, "wb").write(gzip.compress(sd["data"].encode("utf-8")))
        elif sd["how"] == "gzbytes": open(p, "wb").write(gzip.compress(bytes.fromhex(sd["data"])))
        elif sd["how"] == "trunc": open(p, "wb").write(gzip.compress(sd["data"].encode("utf-8"))[:-12])
        else: open(p, "wb").write(sd["data"].encode("utf-8"))
    clock = [c["t0"]]; calls = []; logs = []; prog = []
    inner = Inner(c, calls)
    def mk(): return pc.CachedClient(inner, folder, ttl=c["ttl"], now=lambda: clock[0], log=lambda t: logs.append(re.sub(r": \[Errno.*$", "", t)))
    cl = mk(); res = []
    for op in c["ops"]:
        m = op[0]
        try:
            if m == "advance": clock[0] += op[1]; r = None
            elif m == "rewind": clock[0] -= op[1]; r = None
            elif m == "restart": cl = mk(); r = None
            elif m == "refresh":
                cancel = None
                if op[2] is not None:
                    cnt = [0]
                    def cancel():
                        cnt[0] += 1; return cnt[0] > op[2]
                r = cl.refresh(op[1], progress=lambda a, b, n: prog.append([a, b, n]), cancel=cancel)
            elif m == "bg":
                got = []; t = cl.refresh_in_background(op[1], delay=0, done=got.append); t.join(); r = got
            elif m == "forget": cl.forget(); r = None
            elif m == "shared": r = cl.shared(op[1])
            elif m == "has_copy": r = cl.has_copy()
            elif m == "steps": r = cl.steps()
            elif m == "block":
                shutil.rmtree(folder, ignore_errors=True); open(folder, "w").write("x"); r = None
            elif m == "unblock":
                if os.path.isfile(folder): os.remove(folder)
                r = None
            elif m == "pass":
                r = {"vod_info": lambda: cl.vod_info(3), "series_info": lambda: cl.series_info(4), "short_epg": lambda: cl.short_epg(5, 2),
                     "epg_table": lambda: cl.epg_table(6), "live_url": lambda: cl.live_url(7, "ts")}[op[1]]()
            elif m in ("live_categories", "vod_categories", "series_categories"): r = getattr(cl, m)()
            else: r = getattr(cl, m)(op[1])
            res.append({"ok": r})
        except Exception as e:
            res.append({"err": ename(e)})
    if os.path.isfile(folder): os.remove(folder)
    out.append({"res": res, "calls": calls, "logs": logs, "prog": prog, "files": files_of(folder) if os.path.isdir(folder) else {}})
print(json.dumps(out, ensure_ascii=False))
