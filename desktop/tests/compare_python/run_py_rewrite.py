import json, sys
sys.path.insert(0, "__WORK__")
from dopeiptv.core import url_rewrite as ur
cases = json.load(open(sys.argv[1]))
def rules(lst): return [ur.Rule(r["find"], r["replace"], r["regex"]) for r in lst]
out = []
for c in cases:
    fn, a = c["fn"], c["args"]
    try:
        if fn == "verdict": r = ur._verdict(a[0], a[1], a[2])
        elif fn == "apply":
            rs = rules(a[1])
            if any(ur.problem(x).startswith("too slow") for x in rs): r = {"skip": True}
            else: r = ur.apply(a[0], rs)
        elif fn == "parse": r = [[x.find, x.replace, x.regex] for x in ur.parse(a[0])]
        elif fn == "dump": r = ur.dump(rules(a[0]))
        out.append({"ok": r})
    except Exception as e:
        out.append({"err": type(e).__name__ + ": " + str(e)})
json.dump(out, sys.stdout, ensure_ascii=False)
