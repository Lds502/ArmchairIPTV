"""Scenarios for the saved-lists wrapper (playlistcache.CachedClient): the same operations run through the real Python and the C++ port."""
import gzip, hashlib, json, os, random, sys
rnd = random.Random(int(os.environ.get("SEED", "7")))
N = int(os.environ.get("CASES", "700"))
NAMES = ["Das Erste", "Café ΑΣ", "ÅÄÖ News", "日本 TV", "Sky Sports 1", "Movie İstanbul", "x", "Ünïcode ★"]
METHODS = ["live_streams", "vod_streams", "series_list"]
CATS = ["live_categories", "vod_categories", "series_categories"]
def sha(s): return hashlib.sha1(s.encode()).hexdigest()
def fname(key):
    if key.endswith(":all") or ":" not in key: return key.replace(":", "-") + ".json.gz"
    m, _, c = key.partition(":"); return "%s-%s.json.gz" % (m, sha(c)[:12])
def row(method, i):
    c = rnd.choice([1, 2, 3, "1", "2", "3", None, 4.0])
    r = {"name": rnd.choice(NAMES) + str(i), "category_id": c if rnd.random() < .9 else None, "stream_icon": "http://x/%d.png" % i, "num": i}
    if rnd.random() < .1: del r["category_id"]
    r["stream_id" if method != "series_list" else "series_id"] = i
    for k in ("direct_source", "custom_sid", "tv_archive", "plot", "cast", "rating", "added", "year", "tmdb"):
        if rnd.random() < .5: r[k] = rnd.choice([None, "", 0, "long text " * 3, 7, 2.5, [1], {"a": 1}, "ü"])
    rnd.shuffle(items := list(r.items())); return dict(items)
def doc_text(rows, v=1, t=1000.0, ensure=True):
    return json.dumps({"v": v, "t": t, "rows": rows}, ensure_ascii=ensure)
cases = []
for _ in range(N):
    table = {}
    for m in METHODS: table[m] = [row(m, i) for i in range(rnd.choice([0, 1, 3, 8, 20]))]
    for m in CATS: table[m] = [{"category_id": str(i), "category_name": rnd.choice(NAMES)} for i in range(rnd.choice([0, 2, 4]))]
    if rnd.random() < .08: table["live_categories"] = None
    routes = {}
    ids = [None, "", "1", 2, "3", "all", "99", 0, 1.0, "2"]
    for m in METHODS + CATS:
        for cid in ids + ["x"]:
            key = m + "|" + json.dumps(cid) if m in METHODS else m + "|null"
            if rnd.random() < .35:
                routes[key] = [rnd.choice([{"table": True}, {"fail": rnd.choice(["ConnectionError", "Timeout", "ValueError"])}, {"value": []}, {"value": {}}, {"value": None},
                                           {"value": [{"category_id": "1", "name": "r", "stream_id": 5}]}, {"value": "text"}]) for _ in range(rnd.randint(1, 3))]
    seeds = []
    for _ in range(rnd.choice([0, 0, 1, 3, 6])):
        key = rnd.choice(CATS + [m + ":all" for m in METHODS] + [m + ":" + rnd.choice(["1", "2", "99"]) for m in METHODS])
        meth = key.partition(":")[0]
        rows = [row(meth, 100 + i) for i in range(rnd.choice([0, 1, 4]))]
        kind = rnd.choices(["good", "weird", "notgz", "empty", "truncated", "latin", "notdict"], [10, 6, 1, 1, 1, 1, 1])[0]
        t = rnd.choice([500.0, 1000.0, 100000.0, 1e12, 0, None])
        if kind == "good": text = doc_text(rows, 1, t); data = ("gz", text)
        elif kind == "weird":
            v = rnd.choice([1, 1.0, True, 2, "1", None, 0]); tt = rnd.choice([t, "5", "abc", "", [], {}, [1], True, 7])
            rr = rnd.choice([rows, [], "x", None, {}])
            body = {"v": v, "t": tt}
            if rr is not None: body["rows"] = rr
            data = ("gz", json.dumps(body, ensure_ascii=rnd.random() < .5))
        elif kind == "notgz": data = ("raw", "{}")
        elif kind == "empty": data = ("raw", "")
        elif kind == "truncated": data = ("trunc", doc_text(rows, 1, t))
        elif kind == "latin": data = ("gzbytes", doc_text(rows, 1, t, False).replace("a", "\u00e9").encode("latin-1", "replace").hex())
        else: data = ("gz", rnd.choice(["[]", "[1]", "null", "5", '"s"']))
        seeds.append({"file": fname(key), "how": data[0], "data": data[1]})
    ops = []
    for _ in range(rnd.randint(4, 24)):
        r = rnd.random()
        if r < .30: ops.append([rnd.choice(METHODS), rnd.choice(ids)])
        elif r < .42: ops.append([rnd.choice(CATS)])
        elif r < .50: ops.append(["advance", rnd.choice([10, 3600, 7 * 3600, 400, 1e6])])
        elif r < .58: ops.append(["restart"])
        elif r < .68: ops.append(["refresh", rnd.random() < .4, rnd.choice([None, None, 1, 3])])
        elif r < .72: ops.append(["forget"])
        elif r < .78: ops.append(["shared", rnd.choice(METHODS)])
        elif r < .83: ops.append(["has_copy"])
        elif r < .85: ops.append(["steps"])
        elif r < .88: ops.append(["bg", rnd.random() < .5])
        elif r < .90: ops.append(["block"])
        elif r < .93: ops.append(["unblock"])
        elif r < .96: ops.append(["pass", rnd.choice(["vod_info", "series_info", "short_epg", "epg_table", "live_url"])])
        else: ops.append(["rewind", rnd.choice([100, 2e6])])
    cases.append({"table": table, "routes": routes, "seeds": seeds, "ops": ops, "ttl": rnd.choice([100.0, 3600.0, 6 * 3600.0]), "t0": rnd.choice([1000.0, 5000.5, 1.7e9])})
json.dump(cases, open("plc_cases.json", "w"), ensure_ascii=False)
print(len(cases), "scenarios")
