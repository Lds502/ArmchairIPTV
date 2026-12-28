import json, sys, types, threading, time as _t
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
import datetime as _dt
import backend as B
cases = json.load(open(sys.argv[1]))
clk = [0.0]
def _strftime(f, t=None): return _t.strftime(f, _t.localtime(clk[0]) if t is None else t)
def _localtime(x=None): return _t.localtime(clk[0] if x is None else x)
class Imm:
    def __init__(self, target=None, daemon=None): self.t = target
    def start(self): self.t()
class FakeDT(_dt.datetime):
    @classmethod
    def now(cls, tz=None): return cls.fromtimestamp(clk[0], tz)
LOG = []
def _sleep(s): LOG.append("sleep(%r)" % float(s)); clk[0] += s
B.time = types.SimpleNamespace(time=lambda: clk[0], strftime=_strftime, localtime=_localtime, sleep=_sleep)
B.threading = types.SimpleNamespace(Thread=Imm, RLock=threading.RLock)
B.datetime = FakeDT
def rep(v): return "*" if v is None else str(v)
def norm(v):
    if isinstance(v, (set, frozenset)): return sorted((norm(x) for x in v), key=json.dumps)
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {str(k): norm(x) for k, x in v.items()}
    return v
class Err(Exception): pass
class Fake:
    def __init__(s, d, log): s.d = d; s.log = log
    def _c(s, name, arg=None):
        s.log.append(name + "(" + rep(arg) + ")")
        if name in s.d["fail"]: raise RuntimeError("boom")
    def live_streams(s, cat): s._c("live_streams", cat); return s.d["live_streams"]
    def live_categories(s): return []
    def vod_streams(s, c): return []
    def series_list(s, c): return []
    def short_epg(s, i, limit=None): s._c("short_epg", "%s,%s" % (i, limit)); return s.d["short"].get(str(i), [])
    def epg_table(s, i): s._c("epg_table", i); return s.d["table"].get(str(i), [])
    def timeshift_urls(s, i, dt, mins):
        s._c("timeshift", "%s,%s,%s" % (i, dt.strftime("%Y-%m-%d:%H-%M-%S.%f"), mins))
        return ["ts://%s/%s/%s" % (i, dt.strftime("%Y-%m-%d:%H-%M"), mins), "php://%s/%d/%s" % (i, int(dt.timestamp()), mins), "extra"]
class Xml:
    _MAX_PROG_SECS = 0
    def __init__(s, d):
        s.d = d["xml"]; s._MAX_PROG_SECS = s.d["max"]
        s.sched = [(list(x["starts"]), list(x["stops"]), tuple(x["titles"]), tuple(x["descs"])) for x in s.d["scheds"]]
    def ensure_loaded(s):
        if "ensure_loaded" in s.d["fail"]: raise RuntimeError("boom")
        return s.d["loaded"]
    def _sched_for(s, item):
        i = s.d["chan"].get(item.get("epg_channel_id"))
        return None if i is None else s.sched[i]
    @staticmethod
    def _entry(sc, i): return {"title": sc[2][i], "description": sc[3][i], "start_timestamp": sc[0][i], "stop_timestamp": sc[1][i]}
    def current_programme(s, item):
        sc = s._sched_for(item)
        if not sc: return None
        for i in range(len(sc[0])):
            if sc[0][i] <= clk[0] < sc[1][i]: return {"title": sc[2][i], "start_timestamp": sc[0][i]}
        return None
    def programmes_in(s, item, lo, hi):
        if "programmes_in" in s.d["fail"]: raise RuntimeError("boom")
        sc = s._sched_for(item)
        return [s._entry(sc, i) for i in range(len(sc[0])) if sc[1][i] > lo and sc[0][i] < hi] if sc else []
def resolve(a):
    if isinstance(a, dict) and list(a) == ["$chan"]: return B._chan(a["$chan"])
    return a
out = []
for c in cases:
    log, notes = [], []
    LOG = log
    clk[0] = c["t0"]
    cat = B.Catalog(Fake(c["data"], log))
    cat.note = notes.append
    cat.epg_shift = c["epg_shift"]; cat._auto_shift = c["auto_shift"]; cat.server_offset = c["server_offset"]
    if c["has_xml"]: cat.xmltv = Xml(c["data"])
    cat.on_shift = lambda s: log.append("on_shift(%r)" % float(s))
    res = []
    for op in c["ops"]:
        m, a = op[0], [resolve(x) for x in op[1:]]
        try:
            if m == "advance": clk[0] += a[0]; r = None
            elif m == "guide_shift": r = cat._guide_shift([(_dt.datetime.fromtimestamp(x), _dt.datetime.fromtimestamp(y)) for x, y in a[0]])
            elif m == "live_index_names": r = [n for n, _ in cat.live_index()]
            elif m == "start_detect": cat.start_detect(); r = None
            elif m == "search_guide": r = cat.search_guide(a[0], a[1], a[2])
            else: r = getattr(cat, m)(*a)
            res.append({"ok": norm(r)})
        except Exception as e:
            res.append({"err": type(e).__name__})
    out.append({"res": res, "calls": log, "notes": notes, "shifts": [cat.epg_shift, cat._auto_shift, cat.detecting]})
print(json.dumps(out))
