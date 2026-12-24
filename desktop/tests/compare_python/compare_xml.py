import json
py = json.load(open('__WORK__/py_xml.json')); cc = json.load(open('__WORK__/cpp_xml.json')); cases = json.load(open('__WORK__/xml_cases.json'))
bad = errs = ok = 0
for i, (a, b) in enumerate(zip(py, cc)):
    if "err" in a and "err" in b: errs += 1; continue
    if a == b: ok += 1; continue
    bad += 1
    if bad <= 8: print("DIFF", i, bytes.fromhex(cases[i])[:200]); print("  py ", json.dumps(a, ensure_ascii=False)[:300]); print("  c++", json.dumps(b, ensure_ascii=False)[:300])
print("xml documents:", len(py), len(cc), " parsed:", ok, " both refused:", errs, " differences:", bad)
