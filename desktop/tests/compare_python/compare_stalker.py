import json
py = json.load(open('__WORK__/py_stalker.json')); cc = json.load(open('__WORK__/cpp_stalker.json')); cases = json.load(open('__WORK__/stalker_cases.json'))
def norm(v):
    if isinstance(v, bool): return v
    if isinstance(v, float) and v == v and abs(v) != float('inf') and v == int(v): return int(v)
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    return v
bad = 0
for i, (a, b) in enumerate(zip(py, cc)):
    a, b = norm(a), norm(b)
    if 'err' in a and 'err' in b: a, b = {'err': 1}, {'err': 1}   # both raised: the kind of error differs by language
    if a != b:
        bad += 1
        if bad <= 15:
            print("DIFF", i, cases[i]["fn"], json.dumps(cases[i]["args"], ensure_ascii=False)[:160]); print("   py :", json.dumps(a, ensure_ascii=False)[:300]); print("   c++:", json.dumps(b, ensure_ascii=False)[:300])
print("stalker cases:", len(py), len(cc), " differences:", bad)
