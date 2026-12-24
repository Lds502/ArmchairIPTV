import json
py = json.load(open('__WORK__/py_stalkernet.json')); cc = json.load(open('__WORK__/cpp_stalkernet.json')); cases = json.load(open('__WORK__/stalkernet_cases.json'))
bad = n = errs = 0
def show(i, k, x, y):
    print("DIFF scenario", i, "op", k, json.dumps(cases[i]["ops"][k], ensure_ascii=False)[:240] if k is not None else "(final)")
    print("   py :", json.dumps(x, ensure_ascii=False)[:600]); print("   c++:", json.dumps(y, ensure_ascii=False)[:600])
for i, (a, b) in enumerate(zip(py, cc)):
    first = None
    for k, (x, y) in enumerate(zip(a["res"], b["res"])):
        n += 1
        if "err" in x and "err" in y:
            errs += 1
            if x != y: first = (k, x, y); break
            continue
        if x != y: first = (k, x, y); break
    if first is None:
        for key in ("calls", "files", "max", "headers"):
            if a[key] != b[key]:
                if key == "calls":
                    j = next((t for t, (p, q) in enumerate(zip(a[key], b[key])) if p != q), min(len(a[key]), len(b[key])))
                    first = (None, {key: a[key][max(0, j - 1):j + 1], "n": len(a[key])}, {key: b[key][max(0, j - 1):j + 1], "n": len(b[key])})
                else: first = (None, {key: a[key]}, {key: b[key]})
                break
    if first:
        bad += 1
        if bad <= 10: show(i, *first)
print("stalker-client scenarios:", len(py), len(cc), " calls:", n, " (both raised:", errs, ") differences:", bad)
