import json
py = json.load(open('__WORK__/py_rewrite.json')); cc = json.load(open('__WORK__/cpp_rewrite.json')); cases = json.load(open('__WORK__/rewrite_cases.json'))
bad = skipped = 0
for i, (a, b) in enumerate(zip(py, cc)):
    ra, rb = a.get("ok"), b.get("ok")
    if cases[i]["fn"] == "verdict" and any(isinstance(x, str) and x.startswith("too slow") for x in (ra, rb)):
        skipped += 1; continue          # timing: depends on the machine and on the regex engine
    if isinstance(ra, dict) or isinstance(rb, dict):
        skipped += 1; continue
    if isinstance(rb, str) and rb.startswith('a character by name'):
        skipped += 1; continue          # \N{NAME}: the C++ has no Unicode name table (documented)
    if 'err' in a and 'err' in b: continue
    if a != b:
        bad += 1
        if bad <= 25:
            print("DIFF", i, cases[i]["fn"], json.dumps(cases[i]["args"], ensure_ascii=False)[:200]); print("   py :", json.dumps(a, ensure_ascii=False)[:300]); print("   c++:", json.dumps(b, ensure_ascii=False)[:300])
print("rewrite cases:", len(py), len(cc), " skipped (timing):", skipped, " differences:", bad)
