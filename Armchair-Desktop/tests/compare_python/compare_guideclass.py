import json
py = json.load(open('__WORK__/py_guideclass.json')); cc = json.load(open('__WORK__/cpp_guideclass.json')); cases = json.load(open('__WORK__/guideclass_cases.json'))
bad = ops = 0
def first(a, b, path=""):
    num = lambda v: isinstance(v, (int, float)) and not isinstance(v, bool)
    if num(a) and num(b): return None if a == b else path + ": %r vs %r" % (a, b)
    if type(a) != type(b): return path + ": %r vs %r" % (str(a)[:120], str(b)[:120])
    if isinstance(a, dict):
        for k in sorted(set(a) | set(b)):
            if k not in a or k not in b: return path + "/" + k + ": missing on one side"
            d = first(a[k], b[k], path + "/" + k)
            if d: return d
        return None
    if isinstance(a, list):
        if len(a) != len(b): return path + ": length %d vs %d" % (len(a), len(b))
        for i, (x, y) in enumerate(zip(a, b)):
            d = first(x, y, path + "[%d]" % i)
            if d: return d
        return None
    return None if a == b else path + ": %r vs %r" % (str(a)[:120], str(b)[:120])
for i, (a, b) in enumerate(zip(py, cc)):
    ops += len(a["ops"])
    if a != b:
        bad += 1
        if bad <= 6:
            c = cases[i]
            print("DIFF scenario", i, c["kind"], "ops:", [o["op"] for o in c["ops"]])
            for k in ("log", "progress", "msgs"):
                d = first(a[k], b[k], k)
                if d: print("   ", d)
            for j, (x, y) in enumerate(zip(a["ops"], b["ops"])):
                d = first(x, y, "op%d(%s)" % (j, x["op"]))
                if d: print("   ", d); break
print("guide-class scenarios:", len(py), len(cc), " ops:", ops, " differences:", bad)
