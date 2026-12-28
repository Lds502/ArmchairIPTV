import json, sys
sys.path.insert(0, "__WORK__")
from dopeiptv.providers import boxes as B
cases = json.load(open(sys.argv[1]))
def tree(e): return {"tag": e.tag, "text": e.text, "kids": [tree(k) for k in e]}
out = []
for h in cases:
    try: out.append({"ok": tree(B.parse_xml(bytes.fromhex(h)))})
    except Exception as e: out.append({"err": type(e).__name__})
print(json.dumps(out, ensure_ascii=False))
