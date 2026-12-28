import json, sys
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
import backend as B
cases = json.load(open(sys.argv[1]))
def norm(v):
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, (list, set)): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    return v
out = []
for c in cases:
    fn, a = c["fn"], c["args"]
    try:
        if fn == "chan_of": r = B._chan(*a)
        elif fn == "ident_of": r = B._ident(*a)
        elif fn == "first_of": r = B._first(*a)
        elif fn == "clean_rating": r = B._clean_rating(*a)
        elif fn == "added_date": r = B._added_date(*a)
        elif fn == "vod_row": r = B.Catalog._vod_row(*a)
        elif fn == "split_country": r = B.split_country(*a)
        elif fn == "rebase_nums": B.rebase_nums(a[0]); r = a[0]
        elif fn == "find_by_number": r = B.find_by_number(*a)
        elif fn == "normal_mac": r = B.normal_mac(*a)
        elif fn == "group_categories": r = B.group_categories(a[0], tuple(a[1]), a[2], tuple(a[3]), a[4])
        elif fn == "category_rows": r = B.category_rows(a[0], *a[1:3], *([tuple(a[3]), a[4], tuple(a[5]), a[6]] if len(a) > 3 else []))
        elif fn == "server_clock_offset": r = B.server_clock_offset(*a)
        elif fn == "stream_note":
            class K: server = a[0]
            r = B.stream_note(K(), a[1])
        elif fn == "fill_gaps": r = B.fill_gaps(*a)
        else: r = getattr(B, fn)(*a)
        out.append({"ok": norm(r)})
    except Exception as e:
        out.append({"err": type(e).__name__ + ": " + str(e)})
print(json.dumps(out))
