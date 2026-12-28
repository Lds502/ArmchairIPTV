import json, sys, time, datetime
sys.path.insert(0, "__WORK__")
from dopeiptv.providers import client as C
cases = json.load(open(sys.argv[1]))
out = []
def norm(v):
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    return v
for c in cases:
    k = c["kind"]
    if k == "xtream":
        x = C.XtreamClient(*c["args"]); res = [x.server]
        for call in c["calls"]:
            m, a = call[0], call[1:]
            if m == "timeshift_urls": res.append(x.timeshift_urls(a[0], datetime.datetime.fromtimestamp(a[1]), a[2]))
            else: res.append(getattr(x, m)(*a))
        out.append(res)
    elif k == "m3u":
        real = time.time; time.time = lambda: c["now"]
        m = C.M3UClient("x"); m._parse(c["text"]); m._loaded = True
        res = []
        for call in c["calls"]:
            n, a = call[0], call[1:]
            if n == "channels": res.append(m._channels)
            elif n == "epg_url": res.append(m.epg_url)
            elif n == "timeshift_urls": res.append(m.timeshift_urls(a[0], datetime.datetime.fromtimestamp(a[1]), a[2]))
            else: res.append(getattr(m, n)(*a))
        time.time = real
        out.append(norm(res))
    else:
        n, a = c["name"], c["args"]
        if n == "epg_times":
            s, e = C.epg_times(a[0]); out.append([s.timestamp() if s else None, e.timestamp() if e else None])
        else: out.append(norm(getattr(C, n)(*a)))
print(json.dumps(out))
