import json
py = json.load(open('__WORK__/py_catalogclass.json')); cc = json.load(open('__WORK__/cpp_catalogclass.json')); cases = json.load(open('__WORK__/catalogclass_cases.json'))
bad = n = errs = 0
def show(i, k, x, y):
    print("DIFF scenario", i, "op", k, json.dumps(cases[i]["ops"][k], ensure_ascii=False)[:240] if k is not None else "(final)")
    print("   py :", json.dumps(x, ensure_ascii=False)[:500]); print("   c++:", json.dumps(y, ensure_ascii=False)[:500])
for i, (a, b) in enumerate(zip(py, cc)):
    first = None
    for k, (x, y) in enumerate(zip(a["res"], b["res"])):
        n += 1
        if "err" in x and "err" in y: errs += 1; continue
        if x != y: first = (k, x, y); break
    if first is None:
        for key in ("state", "calls", "notes", "trailers", "empty_note"):
            if a[key] != b[key]: first = (None, {key: a[key]}, {key: b[key]}); break
    if first:
        bad += 1
        if bad <= 10: show(i, *first)
print("catalog-class scenarios:", len(py), len(cc), " calls:", n, " (both raised:", errs, ") differences:", bad)
