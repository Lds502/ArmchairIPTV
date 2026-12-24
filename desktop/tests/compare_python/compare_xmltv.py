import json
py = json.load(open('__WORK__/py_xmltv.json')); cc = json.load(open('__WORK__/cpp_xmltv.json')); cases = json.load(open('__WORK__/xmltv_cases.json'))
bad = parsed = 0
for i, (a, b) in enumerate(zip(py, cc)):
    if "ok" in a: parsed += 1
    if a != b:
        bad += 1
        if bad <= 6:
            print("DIFF case", i, "py:", "err" if "err" in a else "ok", " c++:", "err" if "err" in b else "ok", "now", cases[i]["now"], "keep", cases[i]["keep"])
            if "ok" in a and "ok" in b:
                for k in ("by_name", "by_id"):
                    if a["ok"][k] != b["ok"][k]:
                        x, y = a["ok"][k], b["ok"][k]
                        j = next((t for t, (p, q) in enumerate(zip(x, y)) if p != q), min(len(x), len(y)))
                        print("   ", k, "at", j, "of", len(x), len(y), "\n     py :", json.dumps(x[j:j + 1], ensure_ascii=False)[:400], "\n     c++:", json.dumps(y[j:j + 1], ensure_ascii=False)[:400])
print("xmltv documents:", len(py), len(cc), " parsed:", parsed, " differences:", bad)
