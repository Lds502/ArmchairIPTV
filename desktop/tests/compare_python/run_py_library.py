import json, sys, time
sys.path.insert(0, "__BACKEND__")
import library
cases = json.load(open(sys.argv[1]))
class S:
    def __init__(self, d): self.d = d
    def value(self, k, default=None): return self.d.get(k, default)
    def setValue(self, k, v): self.d[k] = v
def norm(v):
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {str(k): norm(x) for k, x in v.items()}
    return v
def state(d):
    out = {}
    for k, v in d.items():
        try: out[k] = json.loads(v)
        except Exception: out[k] = v
    return out
res = []
for c in cases:
    d = {}
    key = {"resume": "armchair/resume", "continue": "armchair/continue_movies", "show": "armchair/showstate"}[c["k"]]
    if c["init"] is not None: d[key] = c["init"]
    s = S(d); priv = lambda p=c["priv"]: p
    def new():
        if c["k"] == "resume": return library.ResumeStore(s, private=priv)
        if c["k"] == "continue": return library.ContinueList(s, "movies", private=priv)
        return library.ShowState(s, private=priv)
    o = new(); out = []
    for op in c["ops"]:
        m, a = op[0], op[1:]
        try:
            if m == "new": o = new(); r = None
            elif c["k"] == "resume":
                if m == "update": r = o.update(a[0], a[1], a[2], a[3], a[4], now=a[5])
                elif m == "get": r = o.get(a[0])
                elif m == "remove": r = o.remove(a[0])
                elif m == "items": r = o.items()
                else: r = o.clear(a[0], now=a[1])
            elif c["k"] == "continue":
                if m == "add":
                    time.time = lambda t=a[1]: t
                    library.time.time = time.time
                    o.add(a[0]); r = None
                elif m == "remove": r = o.remove(a[0])
                elif m == "items": r = o.items()
                else: r = o.clear(a[0], now=a[1])
            else:
                if m == "note_last": o.note_last(a[0], a[1], now=a[2]); r = None
                elif m == "last_episode": r = o.last_episode(a[0])
                elif m == "mark_seen": o.mark_seen(a[0], now=a[1]); r = None
                elif m == "is_seen": r = o.is_seen(a[0])
                else: r = o.clear(a[0], now=a[1])
            out.append({"r": norm(r), "state": state(d)})
        except Exception as e:
            out.append({"err": type(e).__name__, "state": state(d)})
    res.append(out)
print(json.dumps(res))
