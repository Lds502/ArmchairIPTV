import json
py = json.load(open('__WORK__/py_recommend.json')); cc = json.load(open('__WORK__/cpp_recommend.json')); cases = json.load(open('__WORK__/recommend_cases.json'))
bad = n = 0
def same(a, b):
    if isinstance(a, bool) or isinstance(b, bool): return isinstance(a, bool) and isinstance(b, bool) and a == b
    if isinstance(a, (int, float)) and isinstance(b, (int, float)): return a == b or abs(a - b) <= 1e-12 * max(1, abs(a), abs(b))
    if isinstance(a, dict) and isinstance(b, dict): return list(a) == list(b) and all(same(a[k], b[k]) for k in a)
    if isinstance(a, list) and isinstance(b, list): return len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    return a == b
for i, (a, b) in enumerate(zip(py, cc)):
    n += len(a)
    ok = len(a) == len(b)
    if ok:
        for x, y in zip(a, b):
            if "err" in x and "err" in y: continue
            if not same(x, y): ok = False; break
    if not ok:
        bad += 1
        if bad <= 5:
            for j, (x, y) in enumerate(zip(a, b)):
                if "err" in x and "err" in y: continue
                if not same(x, y):
                    print("DIFF scenario", i, cases[i]["type"], "step", j, (json.dumps(cases[i]["ops"][j]) if cases[i]["type"] in ("taste", "cache") and j < len(cases[i]["ops"]) else "")[:200], "\n  py :", json.dumps(x, ensure_ascii=False)[:400], "\n  c++:", json.dumps(y, ensure_ascii=False)[:400]); break
            else: print("DIFF scenario", i, "length", len(a), len(b))
print("recommend scenarios:", len(py), len(cc), "steps:", n, " differences:", bad)
