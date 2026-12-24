import json
py = json.load(open('__WORK__/py_prefs.json')); cc = json.load(open('__WORK__/cpp_prefs.json')); cases = json.load(open('__WORK__/prefs_cases.json'))
bad = 0; raised = 0
def same(a, b):
    if isinstance(a, bool) or isinstance(b, bool): return a is b if isinstance(a, bool) and isinstance(b, bool) else False
    if isinstance(a, (int, float)) and isinstance(b, (int, float)): return a == b
    if isinstance(a, dict) and isinstance(b, dict): return list(a) == list(b) and all(same(a[k], b[k]) for k in a)
    if isinstance(a, list) and isinstance(b, list): return len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    return a == b
for i, (a, b) in enumerate(zip(py, cc)):
    if "err" in a: raised += 1
    if "err" in a and "err" in b: continue
    if not same(a, b):
        bad += 1
        if bad <= 8: print("DIFF", json.dumps(cases[i], ensure_ascii=False)[:300], "\n   py :", json.dumps(a, ensure_ascii=False)[:300], "\n   c++:", json.dumps(b, ensure_ascii=False)[:300])
print("prefs cases:", len(py), len(cc), " (both raised: %d)" % raised, " differences:", bad)
