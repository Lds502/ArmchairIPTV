import json, os, sys, tempfile, urllib.parse
sys.path.insert(0, "__BACKEND__")
import tmdb as T
cases = json.load(open(sys.argv[1]))
def norm_season(d): return d
out = []
for c in cases:
    res = []
    try:
        if c["type"] == "pure":
            for n in c["names"]: res.append({"ok": list(T.search_title(n))})
            for t in c["titles"]: res.append({"ok": T.generic_episode_title(t)})
            for a, b, m in c["picks"]: res.append({"ok": T.pick(a, b, m)})
            for a, b, m in c["merges"]: res.append({"ok": T.merge_detail(a, b, m)})
            for eps, seasons, m in c["eps"]:
                s2 = {int(s): {int(n): v for n, v in d.items()} for s, d in seasons.items()}
                try: res.append({"ok": T.merge_episodes([dict(e) for e in eps], s2, m)})
                except Exception as e: res.append({"err": type(e).__name__})
        else:
            w = c["world"]; log = []; clk = [1790000000.0]
            def fetch(url):
                log.append(url.replace("api_key=", "K="))
                u = urllib.parse.urlparse(url); q = urllib.parse.parse_qs(u.query); path = u.path
                for sub, msg in w["errors"].items():
                    if sub in path: raise T.TmdbError(msg)
                if path.endswith("/configuration"): return {"images": {}}
                if path.startswith("/3/search/"):
                    return {"results": w["search"].get(q.get("query", [""])[0], [])} if q.get("query", [""])[0] in w["search"] else None
                parts = path.split("/")          # ["", "3", kind, id, ("season", n)]
                if len(parts) >= 6 and parts[2] == "tv" and parts[4] == "season":
                    return w["seasons"].get("tv:%s:%s" % (parts[3], parts[5]))
                return w["details"].get("%s:%s" % (parts[2], parts[3]))
            d = tempfile.mkdtemp() if c["cache"] else None
            mk = lambda lang=c["lang"], key=c["key"]: T.Tmdb(key, lang, d, fetch=fetch, now=lambda: clk[0])
            t = mk()
            for op in c["ops"]:
                k = op[0]
                try:
                    if k == "for_title": r = t.for_title(op[1], op[2], op[3], op[4])
                    elif k == "for_episodes": r = t.for_episodes(op[1], op[2], op[3], op[4])
                    elif k == "find": r = t.find(op[1], op[2], op[3])
                    elif k == "details": r = t.details(op[1], op[2])
                    elif k == "season": r = t.season(op[1], op[2])
                    elif k == "check": r = t.check()
                    elif k == "advance": clk[0] += op[1]; r = None
                    elif k == "reopen": t = mk(op[1], op[2]); r = [t.key, t.lang]
                    elif k == "search_title": r = list(T.search_title(op[1]))
                    res.append({"ok": json.loads(json.dumps(r))})
                except Exception as e:
                    res.append({"err": type(e).__name__ if not isinstance(e, T.TmdbError) else "TmdbError"})
            res.append({"log": log})
            if d: res.append({"files": {f: open(os.path.join(d, f)).read() for f in sorted(os.listdir(d))}})
    except Exception as e:
        res.append({"err": type(e).__name__})
    out.append(res)
print(json.dumps(out))
