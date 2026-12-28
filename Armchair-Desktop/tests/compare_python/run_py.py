"""Runs a scenario against the real dopeiptv stores and prints settings + results as JSON."""
import json, sys
sys.path.insert(0, "__WORK__")
from PyQt6.QtCore import QSettings
from dopeiptv.core import stores, privacy

def norm(v):
    if isinstance(v, (set, frozenset)): return sorted(v)
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    return v

sc = json.load(open(sys.argv[1]))
s = QSettings(sc["settings"])
cache = {}
def store(op):
    key = (op["s"], op.get("k"), op.get("i"))
    if key not in cache:
        if op["s"] == "fav": cache[key] = stores.FavoriteStore(s, op["k"], op["i"])
        elif op["s"] == "hist": cache[key] = stores.HistoryStore(s, op["k"])
        elif op["s"] == "pl": cache[key] = stores.PlaylistStore(s)
        elif op["s"] == "par": cache[key] = stores.ParentalControl(s)
        elif op["s"] == "cat": cache[key] = stores.CategoryOverrides(s, op["k"])
        elif op["s"] == "chan": cache[key] = stores.ChannelOverrides(s, op["k"])
    return cache[key]
results = []
for op in sc["ops"]:
    try:
        if op["s"] == "priv":
            if op["m"] == "set_private": privacy.set_private(*op["a"]); r = None
            elif op["m"] == "clear_recent":
                h = store({"s": "hist", "k": op["hk"]})
                r = privacy.clear_recent(s, s, h, *op["a"])
            else: raise KeyError(op["m"])
        else:
            st = store(op)
            m = op["m"]
            if m == "items_attr": r = st.items
            else: r = getattr(st, m)(*op.get("a", []), **op.get("kw", {}))
        results.append(norm(r))
    except ValueError as e:
        results.append({"error": "ValueError"})
print(json.dumps({"settings": s.d, "results": results}))
