"""Scenarios for the provider clients: Xtream (with its list cache on disk) and M3U, against a scripted fake server."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "20261222")))
ACTIONS = ["authenticate", "get_live_categories", "get_live_streams", "get_vod_categories", "get_vod_streams", "get_series_categories", "get_series", "get_series_info", "get_vod_info", "get_short_epg", "get_simple_data_table", "xmltv"]
def rows(n):
    return [{"stream_id": 100 + i, "name": R.choice(["BBC One", "Σπορτ", "Café", "x"]), "category_id": str(R.randint(1, 3))} for i in range(n)]
def reply():
    c = R.random()
    if c < .55: return {"status": 200, "kind": "json", "value": R.choice([rows(R.randint(1, 5)), rows(R.randint(1, 5)), [], {}, {"x": 1}, None, "str", 0])}
    if c < .62: return {"status": 200, "kind": "json", "value": rows(2), "enc": "iso-8859-1"}
    if c < .66: return {"status": 200, "kind": "text", "body": "<html>portal</html>"}
    if c < .72: return {"status": R.choice([401, 403, 404, 500, 503]), "kind": "json", "value": []}
    if c < .76: return {"status": R.choice([204, 301]), "kind": "text", "body": ""}
    if c < .84: return {"fail": R.choice(["Timeout", "ConnectionError", "RequestException"])}
    if c < .88: return {"status": 200, "kind": "json", "value": rows(1), "enc": "utf-8"}
    return {"status": 200, "kind": "json", "value": rows(R.randint(1, 3)), "ctype": "application/json"}
def auth_reply():
    c = R.random()
    if c < .5: return {"status": 200, "kind": "json", "value": {"user_info": {"auth": R.choice([1, "1", 1, 0, "0", True]), "max_connections": R.choice(["2", 3, "0", None, "x", 0, 1.9]), "status": "Active"}, "server_info": {"url": "h"}}}
    if c < .6: return {"status": 200, "kind": "json", "value": {"user_info": R.choice([[], "x", None])}}
    if c < .7: return {"status": 200, "kind": "json", "value": R.choice([{}, [], {"server_info": {}}])}
    return reply()
def script(action):
    n = R.randint(1, 4)
    out = [auth_reply() if action in ("authenticate",) else reply() for _ in range(n)]
    if action in ("get_short_epg", "get_simple_data_table"):
        for r in out:
            if r.get("kind") == "json" and R.random() < .8: r["value"] = {"epg_listings": [{"title": "dGVzdA==", "start_timestamp": 1700000000}] * R.randint(0, 3)} if R.random() < .85 else {"epg_listings": "x"}
    return out
def xtream():
    secret = R.random() < .5
    routes = {a: script(a) for a in ACTIONS}
    ops = []
    for _ in range(R.randint(6, 26)):
        c = R.random()
        cat = R.choice([None, "", "1", "2", 3, "x"])
        sid = R.choice([5, "7", "abc"])
        if c < .06: ops.append(["authenticate"])
        elif c < .1: ops.append(["account_info"])
        elif c < .17: ops.append([R.choice(["live_categories", "vod_categories", "series_categories"])])
        elif c < .33: ops.append([R.choice(["live_streams", "vod_streams", "series_list"]), cat])
        elif c < .38: ops.append([R.choice(["series_info", "vod_info", "epg_table"]), sid])
        elif c < .43: ops.append(["short_epg", sid, R.choice([8, 24, 500])])
        elif c < .46: ops.append(["xmltv"])
        elif c < .52: ops.append([R.choice(["live_url", "vod_url", "episode_url"]), sid, R.choice(["", "m3u8", "mkv", "ts"])])
        elif c < .56: ops.append(["timeshift_urls", sid, [R.randint(2023, 2024), R.randint(1, 12), R.randint(1, 28), R.randint(0, 23), R.randint(0, 59), R.randint(0, 59)], R.randint(1, 180)])
        elif c < .62: ops.append(["clear_list_cache"])
        elif c < .66: ops.append(["refetch_after"])
        else: ops.append([R.choice(["advance_wall", "advance_mono"]), R.choice([1, 20, 31, 299, 301, 4000, 20 * 86400])])
    seed = []
    if R.random() < .5:
        for _ in range(R.randint(1, 3)):
            key = [R.choice(["get_live_streams", "get_live_categories", "get_vod_streams"]), R.choice([None, "1"])]
            if key[0] == "get_live_categories": key = [key[0]]
            seed.append({"key": key, "data": rows(R.randint(0, 4)), "mtime": R.choice([1000000.0 - 100, 1000000.0 - 10000, 1000000.0 + 5])})
    single = None
    if R.random() < .3:
        single = {"text": json.dumps({"\x1f".join(["get_live_streams", "1"]): [999.0, rows(2)], "get_live_categories": [998.0, rows(1)], "get_vod_streams\x1f": [997.0, rows(1)]}) if R.random() < .85 else "not json",
                  "mtime": R.choice([1000000.0 - 20 * 86400, 1000000.0 - 86400])}
    return {"kind": "xtream", "server": R.choice(["http://h.example:8080", "h2.example/", "https://s.example//", "HTTP://UP.example"]), "user": R.choice(["bob", "Zed Longname", "u"]), "pass": R.choice(["secret1", "pw", "p4ssw0rd!"]),
            "use_cache": R.random() < .8, "seed": seed, "single": single, "routes": routes, "ops": ops, "wall0": 1000000.0, "mono0": 5000.0, "secret": secret}
def m3u_text():
    lines = [R.choice(["#EXTM3U", '#EXTM3U url-tvg="http://g.example/x.xml,http://g2"', "#EXTM3U x-tvg-url='no'"])]
    for i in range(R.randint(0, 6)):
        attrs = R.choice(['tvg-id="a.uk" tvg-logo="http://l/%d.png" group-title="News"', 'group-title=" UK, Sport "', 'catchup="shift" catchup-days="3"', 'catchup-source="?utc=${start}&lutc=${now}" tvg-rec="5"', '', 'catchup="append" catchup-source="&s={utc}"'])
        lines.append('#EXTINF:-1 %s,%s' % (attrs, R.choice(["BBC One", "Café ΑΣ", " ", "Ch %d" % i])))
        if R.random() < .1: lines.append("#EXTVLCOPT:x")
        lines.append(R.choice(["http://s.example/live/%d.ts", "http://s.example/%d/index.m3u8?tok=1", "rtmp://x/%d"]) % i)
    return "\n".join(lines) + R.choice(["", "\n", "\r\n"])
def m3u():
    mode = R.choice(["http", "http", "file", "badfile", "http_latin", "file_cp1252"])
    text = m3u_text()
    ops = []
    for _ in range(R.randint(4, 18)):
        c = R.random()
        if c < .15: ops.append(["authenticate"])
        elif c < .3: ops.append(["live_categories"])
        elif c < .45: ops.append(["live_streams", R.choice([None, "News", "Uncategorized", "x", 5])])
        elif c < .6: ops.append(["live_url", R.choice([1, 2, "3", "x", None, 99])])
        elif c < .75: ops.append(["timeshift_urls", R.choice([1, 2, "3", "x", 99]), [2023, R.randint(1, 12), R.randint(1, 28), R.randint(0, 23), R.randint(0, 59), R.randint(0, 59)], R.randint(1, 120)])
        elif c < .82: ops.append(["clear_list_cache"])
        elif c < .86: ops.append(["epg_url"])
        elif c < .9: ops.append(["change_server", R.choice(["empty", "same"])])
        else: ops.append([R.choice(["advance_wall", "advance_mono"]), R.choice([1, 30, 61, 4000])])
    routes = [R.choice([{"status": 200}, {"status": 200}, {"status": 404}, {"fail": "ConnectionError"}, {"status": 200, "empty": True}]) for _ in range(4)]
    return {"kind": "m3u", "mode": mode, "text": text, "routes": routes, "ops": ops, "wall0": 1700000000.0, "mono0": 100.0,
            "latin_text": text.replace("Caf\u00e9", "Caf\u00e9").replace("\u0391\u03a3", "AS") if mode in ("http_latin", "file_cp1252") else None}
cases = [xtream() if R.random() < .7 else m3u() for _ in range(int(os.environ.get("CASES", "700")))]
json.dump(cases, open("__WORK__/net_cases.json", "w"), ensure_ascii=False)
print(len(cases), "scenarios,", sum(len(c["ops"]) for c in cases), "calls")
