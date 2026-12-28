import json
py = json.load(open('__WORK__/py_library.json')); cc = json.load(open('__WORK__/cpp_library.json')); cases = json.load(open('__WORK__/library_cases.json'))
bad = n = errs = 0
for i, (a, b) in enumerate(zip(py, cc)):
    for k, (x, y) in enumerate(zip(a, b)):
        n += 1
        if 'err' in x and 'err' in y:
            errs += 1
            x = {'state': x.get('state')}; y = {'state': y.get('state')}
        if x != y:
            bad += 1
            if bad <= 12:
                print("DIFF scenario", i, cases[i]["s"], "op", k, json.dumps(cases[i]["ops"][k], ensure_ascii=False)[:200])
                print("   init:", json.dumps(cases[i].get("init"), ensure_ascii=False)[:200]); print("   py :", json.dumps(x, ensure_ascii=False)[:400]); print("   c++:", json.dumps(y, ensure_ascii=False)[:400])
            break
    if len(a) != len(b): bad += 1; print("LENGTH", i)
print("library scenarios:", len(py), len(cc), " operations:", n, " (both raised:", errs, ") differences:", bad)
