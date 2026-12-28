import json, re, sys
a = json.load(open("py_out.json")); b = json.load(open("cpp_out.json"))
def vol(s):
    # a history time stamp written "now" differs between the two runs
    if not isinstance(s, str): return s
    s = re.sub(r'"_watched_at": "20\d\d-\d\d-\d\dT[\d:.]+"', '"_watched_at": "NOW"', s)
    return re.sub(r'"id": "[0-9a-f]{8}"', '"id": "GENERATED"', s)      # ids made up for new playlists
bad = 0
for k in sorted(set(a["settings"]) | set(b["settings"])):
    x, y = a["settings"].get(k), b["settings"].get(k)
    if vol(x) != vol(y):
        bad += 1
        print("SETTING DIFFERS:", k); print("  py :", str(x)[:300]); print("  c++:", str(y)[:300])
for i, (x, y) in enumerate(zip(a["results"], b["results"])):
    xs, ys = json.dumps(x), json.dumps(y)
    if vol(xs) != vol(ys):
        bad += 1
        print("RESULT", i, "DIFFERS"); print("  py :", xs[:300]); print("  c++:", ys[:300])
print("settings keys:", len(a["settings"]), " results:", len(a["results"]), " differences:", bad)
sys.exit(1 if bad else 0)
