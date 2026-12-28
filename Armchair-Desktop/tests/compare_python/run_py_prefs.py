import json, sys
sys.path.insert(0, "__BACKEND__")
import prefs as P
cases = json.load(open(sys.argv[1]))
def norm(v):
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    if isinstance(v, set): return sorted(v)
    return v
def run(c):
    f, a = c[0], c[1:]
    if f == "rows_for": return P.rows_for(a[0])
    if f == "page_info": return P.page_info(a[0])
    if f == "step": return P.step({"choices": P.OWN_CHOICES.get(a[0], P.BY_ID[a[0]]["choices"])}, a[1], a[2])
    if f == "label_of": return P.label_of({"choices": P.OWN_CHOICES.get(a[0], P.BY_ID[a[0]]["choices"])}, a[1])
    if f == "describe_account":
        import time
        real = time.time; time.time = lambda: a[1]
        try: return P.describe_account(a[0])
        finally: time.time = real
    if f == "order_channels": return P.order_channels(a[0], a[1], set(a[2]), a[3])
    if f == "set_fonts": P.set_fonts(a[0]); return None
    return getattr(P, f)(*a)
out = []
for c in cases:
    try: out.append({"ok": norm(run(c))})
    except Exception as e: out.append({"err": type(e).__name__})
print(json.dumps(out))
