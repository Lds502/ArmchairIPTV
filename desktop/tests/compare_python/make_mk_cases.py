"""Scenarios for make_client: the client chosen for a playlist, the Nerd page's session settings on it, and its address hooks."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "11")))
N = int(os.environ.get("CASES", "700"))
UAS = ["", "vlc", "kodi", "Chrome", " custom UA ", "mag"]
def settings():
    s = {}
    if R.random() < .75: s["nerd_enabled"] = R.choice(["true", "yes", "1", "on", "true", "false"])
    if R.random() < .4: s["nerd_user_agent"] = R.choice(UAS)
    if R.random() < .4: s["nerd_headers"] = R.choice(["X-A: 1\nX-B=2", "Referer: H\nAccept: x", "", "User-Agent: hdr", "bad line"])
    if R.random() < .3: s["nerd_referer"] = R.choice(["http://ref/", " ", "R1"])
    if R.random() < .4: s["nerd_proxy"] = R.choice(["http://px:8080", "socks5://p:1", " ", "direct"])
    if R.random() < .3: s["nerd_udpxy"] = R.choice(["router:4022/", "http://u:1//", ""])
    if R.random() < .3: s["nerd_picon_dir"] = "/tmp/nerdpicons"
    if R.random() < .15: s["nerd_picon_override"] = "yes"
    if R.random() < .3: s["nerd_epg_map_p1"] = '{"101": "mapped1", "102": 5, "103": ""}'
    if R.random() < .3: s["nerd_chno_p1"] = '{"101": 50, "102": 51}'
    return s
RULES = [[{"find": "http://", "replace": "https://"}], [{"find": ":8080", "replace": ":9090"}, {"find": "/live/", "replace": "/l/"}],
         [{"find": r"(\d+)\.ts", "replace": r"\1.m3u8", "regex": True}], [{"find": "x", "replace": "y"}, {"find": "", "replace": "z"}, "junk"],
         json.dumps([{"find": "stream", "replace": "S"}]), "not json", [], None, [{"find": r"(\w+)+$", "replace": "!", "regex": True}], [{"find": "http://h", "replace": "udp://@239.0.0.1:1234"}]]
def options(kind):
    o = {}
    if R.random() < .35: o["user_agent"] = R.choice(UAS)
    if R.random() < .3: o["headers"] = R.choice(["X-S: s\nX-A: over", "", "User-Agent: own"])
    if R.random() < .2: o["referer"] = R.choice([" http://r/ ", ""])
    if R.random() < .3: o["proxy"] = R.choice(["direct", "OFF", "http://own:1", ""])
    if R.random() < .25: o["udpxy"] = R.choice(["router:4022/", " http://own:9/// ", ""])
    if R.random() < .6: o["rewrite"] = R.choice(RULES)
    return o
def rows(n, base=100):
    return [{"stream_id": base + i, "name": R.choice(["BBC One HD", "sky news", "ITV", "NoPicon", "Ünï"]), "category_id": str(R.randint(1, 3)), "stream_icon": R.choice(["", "http://old/x.png"]),
             "num": i + 1, "epg_channel_id": R.choice(["", "e1"])} for i in range(n)]
M3U = "#EXTM3U\n#EXTINF:-1 tvg-id=\"a\" tvg-logo=\"http://l/a.png\" group-title=\"G\",BBC One HD\nhttp://h:8080/live/1.ts\n#EXTINF:-1 group-title=\"G\",Udp Chan\nudp://@239.1.1.1:1234\n#EXTINF:-1,Other\nhttp://h/stream/2.ts\n"
cases = []
for _ in range(N):
    kind = R.choice(["xtream", "xtream", "m3u", None, "bogus", "demo", "xtream_missing"])
    pl = {"id": R.choice(["p1", "p1", "p2", "", None, 5]), "name": "n"}
    if kind == "m3u": pl.update(kind="m3u", server="http://m3u.example/list.m3u")
    elif kind == "demo": pl.update(kind="demo")
    elif kind == "xtream_missing": pl.update(kind="xtream", server="http://h:8080")
    else:
        if kind: pl["kind"] = kind
        pl.update(server=R.choice(["http://h:8080", "h:8080/", "http://h"]), username="bob", password="pw")
    if R.random() < .85 and kind != "demo": pl["options"] = options(kind)
    ops = []
    for _ in range(R.randint(2, 9)):
        r = R.random()
        if r < .25: ops.append(["live_streams", R.choice([None, "1", 2])])
        elif r < .5: ops.append(["live_url", R.choice([101, "102", 3, 0, "x", 1.5, 2]), R.choice(["ts", "m3u8", ""])])
        elif r < .65: ops.append(["vod_url", R.choice([7, "8"]), R.choice(["mkv", None, "mp4"])])
        elif r < .75: ops.append(["episode_url", R.choice([7, "8"]), R.choice(["mkv", None])])
        elif r < .87: ops.append(["timeshift_urls", R.choice([101, "102"]), [2024, 3, 5, 20, 15, 0], R.choice([30, 90])])
        elif r < .93: ops.append(["live_categories"])
        else: ops.append(["authenticate"])
    routes = {"authenticate": [{"status": 200, "kind": "json", "value": {"user_info": {"auth": 1}}}],
              "get_live_streams": [{"status": 200, "kind": "json", "value": R.choice([rows(R.randint(1, 4)), rows(3), [], {"x": 1}, None, "s"])}],
              "get_live_categories": [{"status": 200, "kind": "json", "value": [{"category_id": "1", "category_name": "A"}]}]}
    cases.append({"settings": settings(), "playlist": pl, "kind": kind, "ops": ops, "routes": routes, "m3u": M3U})
json.dump(cases, open("mk_cases.json", "w"), ensure_ascii=False)
print(len(cases), "scenarios")
