import json, sys
py = json.load(open('__WORK__/py_client.json')); cc = json.load(open('__WORK__/cpp_client.json')); cases = json.load(open('__WORK__/client_cases.json'))
def norm(v):
    if isinstance(v, float) and v == int(v): return int(v)
    if isinstance(v, list): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    return v
bad = 0
for i, (a, b) in enumerate(zip(py, cc)):
    a, b = norm(a), norm(b)
    if a != b:
        bad += 1
        if bad <= 12:
            c = cases[i]
            print("DIFF case", i, c["kind"], c.get("name", ""), json.dumps(c.get("args", c.get("text", ""))[:3] if isinstance(c.get("args"), list) else c.get("name"))[:150])
            if isinstance(a, list) and isinstance(b, list) and len(a) == len(b):
                for j, (x, y) in enumerate(zip(a, b)):
                    if x != y: print("   item", j, "call", c.get("calls", [None]*99)[j-1 if c["kind"]=="xtream" else j] if "calls" in c else "", "\n    py :", json.dumps(x)[:300], "\n    c++:", json.dumps(y)[:300]); break
            else: print("   py :", json.dumps(a)[:300], "\n   c++:", json.dumps(b)[:300])
print("cases:", len(py), len(cc), " differences:", bad)
