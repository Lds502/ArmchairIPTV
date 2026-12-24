import json
py = json.load(open('__WORK__/py_fetch.json')); cc = json.load(open('__WORK__/cpp_fetch.json')); cases = json.load(open('__WORK__/fetch_cases.json'))
bad = 0
for i, (a, b) in enumerate(zip(py, cc)):
    if a != b:
        bad += 1
        if bad <= 6: print("DIFF", i, cases[i]["t"], "\n   py :", json.dumps(a)[:500], "\n   c++:", json.dumps(b)[:500])
print("fetch scenarios:", len(py), len(cc), " differences:", bad)
