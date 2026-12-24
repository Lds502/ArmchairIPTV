import base64, json, sys, time as _rt, types
sys.path.insert(0, "__WORK__")
from datetime import datetime
from dopeiptv.providers import epg_real as E
wall = [0.0]
FT = types.SimpleNamespace(**{k: getattr(_rt, k) for k in dir(_rt) if not k.startswith("_")}); FT.time = lambda: wall[0]
E.time = FT
class FD(datetime):
    @classmethod
    def now(cls, tz=None): return datetime.fromtimestamp(wall[0], tz)
E.datetime = FD
out = []
for c in json.load(open(sys.argv[1])):
    wall[0] = c["now"]
    try:
        by_id, by_name = E.parse_xmltv(base64.b64decode(c["b"]), c["keep"])
        out.append({"ok": {"by_id": [[k, list(v[0]), list(v[1]), list(v[2]), list(v[3])] for k, v in by_id.items()], "by_name": sorted(by_name.items())}})
    except Exception as e:
        out.append({"err": 1})
print(json.dumps(out))
