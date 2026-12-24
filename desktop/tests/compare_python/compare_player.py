import json
py = json.load(open('__WORK__/py_player.json')); cc = json.load(open('__WORK__/cpp_player.json')); cases = json.load(open('__WORK__/player_cases.json'))
bad = raised = 0
def same(a, b):
    if isinstance(a, bool) or isinstance(b, bool): return isinstance(a, bool) and isinstance(b, bool) and a == b
    if isinstance(a, (int, float)) and isinstance(b, (int, float)): return a == b
    if isinstance(a, dict) and isinstance(b, dict): return list(a) == list(b) and all(same(a[k], b[k]) for k in a)
    if isinstance(a, list) and isinstance(b, list): return len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    return a == b
# the one deliberate difference: what "not available" says (the C++ build has no PyQt6 or python-mpv)
for x in py + cc:
    if isinstance(x.get('ok'), list) and len(x['ok']) == 2 and x['ok'][0] == 'window' and 'embedded video needs' in str(x['ok'][1]): x['ok'][1] = 'NOT AVAILABLE'
for i, (a, b) in enumerate(zip(py, cc)):
    if "err" in a: raised += 1
    if "err" in a and "err" in b: continue
    if not same(a, b):
        bad += 1
        if bad <= 8: print("DIFF", json.dumps(cases[i], ensure_ascii=False)[:300], "\n   py :", json.dumps(a, ensure_ascii=False)[:300], "\n   c++:", json.dumps(b, ensure_ascii=False)[:300])
print("player-helper cases:", len(py), len(cc), " (both raised: %d)" % raised, " differences:", bad)
