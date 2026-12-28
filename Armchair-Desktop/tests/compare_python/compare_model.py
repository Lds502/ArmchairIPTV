import json
py = json.load(open('__WORK__/py_model.json')); cc = json.load(open('__WORK__/cpp_model.json')); cases = json.load(open('__WORK__/model_cases.json'))
bad = ops = 0
def runs_sorted(lg):
    # a flush walks a set: the rows are announced in no fixed order, so runs of "changed" lines compare as sets
    out, run = [], []
    for x in lg + [None]:
        if x is not None and x.startswith("changed:"): run.append(x); continue
        out += sorted(run); run = []
        if x is not None: out.append(x)
    return out
def same(a, b):
    if isinstance(a, bool) or isinstance(b, bool): return isinstance(a, bool) and isinstance(b, bool) and a == b
    if isinstance(a, (int, float)) and isinstance(b, (int, float)): return a == b
    if isinstance(a, dict) and isinstance(b, dict): return list(a) == list(b) and all(same(a[k], b[k]) for k in a)
    if isinstance(a, list) and isinstance(b, list): return len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    return a == b
for i, (a, b) in enumerate(zip(py, cc)):
    a['log'] = runs_sorted(a['log']); b['log'] = runs_sorted(b['log'])
    ops += len(a["res"])
    if "err" in str(a["res"]) and "err" in str(b["res"]): pass
    if not same(a, b):
        bad += 1
        if bad <= 5:
            for j, (x, y) in enumerate(zip(a["res"], b["res"])):
                if not same(x, y): print("DIFF scenario", i, "op", j, json.dumps(cases[i]["ops"][j])[:200], "\n  py :", json.dumps(x)[:300], "\n  c++:", json.dumps(y)[:300]); break
            else:
                print("DIFF scenario", i, "log\n  py :", a["log"][:12], "\n  c++:", b["log"][:12])
print("model scenarios:", len(py), len(cc), "ops:", ops, " differences:", bad)
