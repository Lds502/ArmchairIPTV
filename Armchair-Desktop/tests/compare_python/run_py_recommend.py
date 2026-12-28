import json, os, sys, tempfile, types
sys.path.insert(0, "__BACKEND__")
import recommend as RC
cases = json.load(open(sys.argv[1]))
clk = [0.0]; mono = [0.0]
RC.time = types.SimpleNamespace(time=lambda: clk[0], monotonic=lambda: mono[0], sleep=lambda s: None)
class St:
    def __init__(s): s.d = {}
    def value(s, k, d=None): return s.d.get(k, d)
    def setValue(s, k, v): s.d[k] = v
def sortd(v):
    if isinstance(v, dict): return {k: sortd(v[k]) for k in sorted(v)}
    if isinstance(v, (list, tuple)): return [sortd(x) for x in v]
    if isinstance(v, (set, frozenset)): return sorted(sortd(x) for x in v)
    return v
def prof(p): return sortd(p)
out = []
for c in cases:
    res = []
    try:
        if c["type"] == "taste":
            clk[0] = c["now"]; mono[0] = 1000.0
            st = St(); st.d["k"] = c["init"]; allow = [True]
            t = RC.Taste(st, "k", allowed=lambda: allow[0])
            for op in c["ops"]:
                k = op[0]
                try:
                    if k == "record": r = t.record(op[1], op[2], op[3], op[4], op[5], op[6], op[7], op[8])
                    elif k == "clear": r = t.clear(op[1], op[2])
                    elif k == "fill_meta": r = t.fill_meta(lambda kind, i, tab=op[1]: tab.get("%s:%s" % (kind, i)))
                    elif k == "missing_meta": r = [list(x) for x in t.missing_meta()]
                    elif k == "seen": r = sorted(list(x) for x in t.seen())
                    elif k == "ready": r = t.ready()
                    elif k == "top_cats": r = t.top_cats(op[1], op[2])
                    elif k == "profile": r = prof(t.profile(op[1], op[2]))
                    elif k == "advance": mono[0] += op[1]; clk[0] += op[1]; r = None
                    elif k == "allow": allow[0] = op[1]; r = None
                    elif k == "reload": t = RC.Taste(st, "k", allowed=lambda: allow[0]); r = len(t.entries)
                    elif k == "rank":
                        p = t.profile(None, op[2]) if op[2] is not None else t.profile(None)
                        rows, unk = RC.rank(op[1], p, t.seen(), lambda r: r, op[3], op[4])
                        r = [rows, unk]
                    res.append({"ok": json.loads(json.dumps(r))})
                except Exception as e:
                    res.append({"err": type(e).__name__})
            res.append({"saved": st.d.get("k")})
            res.append({"entries": json.loads(json.dumps(t.entries))})
        elif c["type"] == "pure":
            for m in c["metas"]:
                res.append({"ok": {"facets": RC.facets(m), "countries": RC.countries(m), "source": RC.source(m), "has": RC.has_facets(m)}})
            for e in c["entries"]: res.append({"ok": RC.weight(e)})
            for v in c["values"]: res.append({"ok": RC._split(v)})
            ents = c["entries"]
            res.append({"ok": prof(RC.build_profile(ents, W0 := 1790000000.0))})
            p = RC.build_profile(ents, W0)
            res.append({"ok": RC.has_taste(p)})
            for m in c["metas"]: res.append({"ok": list(RC.score_item(m, p))})
        elif c["type"] == "cache":
            d = tempfile.mkdtemp(); path = os.path.join(d, "sub", "meta.json")
            if c["preload"]:
                os.makedirs(os.path.dirname(path)); open(path, "w").write(json.dumps({"p:movie:1": {"genre": "Drama"}, "p:movie:2": 5, "p:movie:3": {"cast": "x"}}))
            mc = RC.MetaCache(path)
            for op in c["ops"]:
                if op[0] == "put": mc.put(op[1], op[2]); r = None
                elif op[0] == "get": r = mc.get(op[1])
                elif op[0] == "has": r = mc.has(op[1])
                else: mc.save(); mc = RC.MetaCache(path); r = len(mc.data)
                res.append({"ok": json.loads(json.dumps(r))})
            mc.save()
            res.append({"file": open(path).read() if os.path.exists(path) else None})
        else:
            d = tempfile.mkdtemp(); mc = RC.MetaCache(os.path.join(d, "m.json")); idle = []
            fetch_tab = {}
            for b in c["batches"]:
                for it in b: fetch_tab[it["k"]] = it
            def fetch(it):
                if fetch_tab[it["k"]]["fail"]: raise OSError("no")
                return it["meta"]
            f = RC.MetaFetcher(fetch, mc, lambda it: it["k"], on_idle=lambda n: idle.append(n), delay=0)
            for b in c["batches"]:
                res.append({"ok": f.submit(b, c["limit"])})
                while True:
                    th = f.thread
                    if th is None: break
                    th.join(5)
                    if f.thread is th and not th.is_alive(): f.thread = None; break
                res.append({"ok": [sorted(f.failed), f.pending(), sorted(mc.data), idle[:]]})
            res.append({"file": open(os.path.join(d, "m.json")).read() if os.path.exists(os.path.join(d, "m.json")) else None})
    except Exception as e:
        res.append({"err": type(e).__name__})
    out.append(res)
print(json.dumps(out))
