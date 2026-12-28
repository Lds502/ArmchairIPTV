"""Scenarios for the Stalker client against a scripted portal: the handshake and token, paged lists, series, links, the guide and the archive."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "5")))
N = int(os.environ.get("CASES", "600"))
NAMES = ["Das Erste", "ZDF HD", " spaced  name ", "Café ΑΣ", "日本 TV", "None", "Sky & Co <1>", "x", "", "Movie: The End", "Show 2024"]
WALL0 = 1700000000.0
DAY = 86400


def S(js, status=200):
    return {"status": status, "json": {"js": js}}


def rt(t, a, seq, q=None, ep=None):
    return {"t": t, "a": a, "q": q or {}, "ep": ep, "seq": seq}


def stamp_str(ts):
    import datetime
    return datetime.datetime.fromtimestamp(ts, datetime.timezone.utc).strftime("%Y-%m-%d %H:%M:%S")


def maybe_bad(spec):
    r = R.random()
    if r < .03: return {"fail": "Timeout"}
    if r < .05: return {"fail": "ConnectionError"}
    if r < .07: return {"status": 500, "body": ""}
    if r < .09: return {"status": 404, "body": ""}
    if r < .11: return {"status": 200, "body": "<html>nope</html>"}
    if r < .13: return {"status": 200, "body": "Authorization failed"}
    if r < .14: return {"status": 401, "body": ""}
    if r < .15: return {"status": 200, "json": {"text": "unauthorised request"}}
    if r < .16: return {"status": 200, "json": []}
    if r < .17: return {"status": 403, "body": ""}
    return spec


def pageify(route_t, route_a, rows, base_q, per, with_total, ignore_p, bare):
    """routes for a paged list: one route per page"""
    routes = []
    pages = [rows[i:i + per] for i in range(0, len(rows), per)] or [[]]
    for n, pg in enumerate(pages, 1):
        if bare:
            js = pg
        else:
            js = {"data": pg}
            if with_total: js["total_items"] = len(rows); js["max_page_items"] = per
            elif R.random() < .5: js["max_page_items"] = per
        routes.append(rt(route_t, route_a, [maybe_bad(S(js)) if R.random() < .12 else S(js)], dict(base_q, p=str(n))))
    if ignore_p:
        routes = [rt(route_t, route_a, [S({"data": pages[0], "total_items": 0, "max_page_items": 0})], base_q)]
    elif R.random() < .3:
        routes.append(rt(route_t, route_a, [S({"data": []})], base_q))
    return routes


def chan(i):
    cmd = R.choice(["ffmpeg http://localhost/ch/%d_" % i, "http://direct.tv/%d.ts" % i, "auto http://x.tv/%d" % i, "", "rtp://239.1.1.%d:5000" % i, "ffmpeg http://localhost/ch/%d_ position:0 media_len:10" % i])
    c = {"id": R.choice([str(100 + i), 100 + i, "ch%d" % i, None, 0, "  "]), "name": R.choice(NAMES), "number": R.choice([i + 1, str(i + 1), 0, "x", None]),
         "cmd": cmd, "tv_genre_id": R.choice(["1", "2", 3, "", None, "x"]), "logo": R.choice(["", "a.png", "/l/b.png", "http://c.tv/c.png", "sub/d.png", None]),
         "xmltv_id": R.choice(["", "ch.%d" % i, None]), "censored": R.choice([0, 1, "1", None])}
    if R.random() < .25: c["cmds"] = [{"url": "ffmpeg http://alt/%d" % i}]; c["cmd"] = ""
    if R.random() < .4: c[R.choice(["tv_archive", "archive", "enable_tv_archive"])] = R.choice([1, "1", 0, "yes", True]); c["tv_archive_duration"] = R.choice([0, 24, 70, "48", "x", None, 168])
    return c


def title(i, series_ok):
    t = {"id": R.choice([str(500 + i), 500 + i, "m%d" % i]), "name": R.choice(NAMES), "o_name": R.choice(["", "Orig", None]), "cmd": R.choice(["/media/%d.mpg" % i, "ffmpeg http://v.tv/%d.mkv" % i, "", "http://v.tv/%d.mp4" % i]),
         "category_id": R.choice(["10", "11", "", None, 12]), "year": R.choice(["2020", "", None, " 1999 "]), "time": R.choice([90, "120", 0, "x", None]), "rating_imdb": R.choice(["7.5", "", None, "x"]),
         "rating_kinopoisk": R.choice(["", "8.1"]), "screenshot_uri": R.choice(["", "p/%d.jpg" % i, "/p/%d.jpg" % i, "http://i.tv/%d.jpg" % i]), "added": R.choice(["2023-01-02 03:04:05", "", None, 1700000000, "x"]),
         "description": R.choice(["plot", "", None]), "actors": "A, B", "director": "D", "genres_str": "Drama", "censored": R.choice([0, 1])}
    if series_ok and R.random() < .5:
        t["is_series"] = R.choice([1, "1"])
        if R.random() < .4: t["series"] = R.choice([[1, 2, 3], ["1", "2"], [], "x", None])
    return t


def case(ci):
    c = {"wall0": WALL0 + R.randint(0, 3 * DAY) + R.choice([0, 0, .5]), "mono0": float(R.randint(100, 5000))}
    base = R.choice(["http://p.tv", "p.tv:8080/c/", "http://p.tv/stalker_portal/c", "http://p.tv/portal.php", "http://p.tv/stalker_portal/server/load.php", " https://p.tv/ ", "http://[::1]:99/c/index.html"])
    c["server"] = base
    c["mac"] = R.choice(["00:1A:79:12:34:56", "00-1a-79-12-34-56", "001a79123456", "abc", "00:1a:79:aa:bb:cc"])
    c["use_cache"] = R.random() < .6
    routes = []
    # ---- the handshake and the profile ----
    hs = R.choice(["ok"] * 12 + ["second", "second", "html", "refused", "none", "down", "notoken", "renew", "renew", "renew"])
    tok = lambda n: S({"token": "TOKEN%d" % n, "random": R.choice(["rnd", "", None])})
    if hs == "ok": routes.append(rt("stb", "handshake", [tok(1), tok(2), tok(3), tok(4)]))
    elif hs == "second":
        routes.append(rt("stb", "handshake", [{"status": 404, "body": ""}], ep="/portal.php"))
        routes.append(rt("stb", "handshake", [tok(1), tok(2), tok(3)], ep="/server/load.php"))
    elif hs == "html": routes.append(rt("stb", "handshake", [{"status": 200, "body": "<html/>"}, tok(1), tok(2)]))
    elif hs == "refused": routes.append(rt("stb", "handshake", [{"status": 401, "body": ""}, tok(1)]))
    elif hs == "none": routes.append(rt("stb", "handshake", [S({})]))
    elif hs == "down": routes.append(rt("stb", "handshake", [{"fail": R.choice(["Timeout", "ConnectionError", "RequestException"])}, tok(1), tok(2)]))
    elif hs == "notoken": routes.append(rt("stb", "handshake", [S({"token": ""}), S([]), S({"token": 5})]))
    else: routes.append(rt("stb", "handshake", [tok(1), tok(2), {"status": 200, "body": "Authorization failed"}, tok(4)]))
    prof = {"id": R.choice(["7", 7, "", 0, None]), "status": R.choice([0, 0, 0, "0", 1, None]), "login": R.choice(["user1", None, ""]), "blocked": R.choice([0, 0, 0, 1, "1"]),
            "max_connections": R.choice(["2", 3, 0, "x", None]), "default_timezone": R.choice(["Europe/Berlin", "", None]), "expire_billing_date": R.choice(["2031-02-03", "", "0000-00-00 00:00:00", None])}
    if R.random() < .3: del prof["id"]
    if R.random() < .1: prof["block_msg"] = "banned"
    if R.random() < .75: prof.update(id=R.choice(["7", 7]), status=R.choice([0, "0"]), blocked=R.choice([0, "0", None]))
    pseq = [S(prof)] if R.random() < .8 else [R.choice([S({}), S([]), S("x"), {"status": 401, "body": ""}, {"status": 500, "body": ""}, {"fail": "Timeout"}]), S(prof)]
    routes.append(rt("stb", "get_profile", pseq))
    routes.append(rt("account_info", "get_main_info", [maybe_bad(S(R.choice([{"end_date": "2030-01-01 10:00:00", "max_connections": "3"}, {"phone": "March 5, 2031"}, {"expire_billing_date": "01.02.2033"}, {}, [], "x"]))) if R.random() < .5 else S({"end_date": "2029-05-06"})]))
    # ---- live ----
    nch = R.randint(0, 8)
    chans = [chan(i) for i in range(nch)]
    genres = [{"id": "*", "title": "All"}, {"id": "1", "title": "News"}, {"id": "2", "name": "Sport"}, {"id": 3, "title": "  Film "}, {"id": "", "title": "empty"}, "junk", {"id": "4"}]
    routes.append(rt("itv", "get_genres", [maybe_bad(S({"data": genres})) if R.random() < .4 else S({"data": genres})]))
    mode = R.choice(["all", "all", "genre", "both-404", "bare"])
    if mode == "all": routes.append(rt("itv", "get_all_channels", [maybe_bad(S({"data": chans})), S({"data": chans})]))
    elif mode == "bare": routes.append(rt("itv", "get_all_channels", [S(chans)]))
    else:
        routes.append(rt("itv", "get_all_channels", [R.choice([{"status": 404, "body": ""}, {"status": 405, "body": ""}, S({"data": []}), S([])])]))
        if mode == "genre":
            for g in ["*", "1", "2", "3"]:
                routes += pageify("itv", "get_ordered_list", chans, {"genre": g}, R.choice([2, 3, 14]), R.random() < .6, R.random() < .1, R.random() < .1)
    # ---- films and series ----
    series_mod = R.choice(["series", "vod", "none", "html"])
    if series_mod == "series": routes.append(rt("series", "get_categories", [S({"data": [{"id": "*", "title": "All"}, {"id": "20", "title": "Series A"}]})]))
    elif series_mod == "none": routes.append(rt("series", "get_categories", [R.choice([{"status": 404, "body": ""}, S({"data": [{"id": "*"}]}), S([]), {"status": 500, "body": ""}, {"fail": "Timeout"}])]))
    elif series_mod == "html": routes.append(rt("series", "get_categories", [{"status": 200, "body": "<html/>"}]))
    routes.append(rt("vod", "get_categories", [S({"data": [{"id": "*", "title": "All"}, {"id": "10", "title": "Action"}, {"id": "11", "name": "Drama"}]})]))
    titles = [title(i, series_mod == "vod") for i in range(R.randint(0, 8))]
    stitles = [title(i + 20, False) for i in range(R.randint(0, 4))]
    for mod, rows in (("vod", titles), ("series", stitles)):
        for cat in ["*", "10", "11", "20"]:
            routes += pageify(mod, "get_ordered_list", rows, {"category": cat}, R.choice([2, 3, 14]), R.random() < .6, R.random() < .1, R.random() < .1)
    # seasons and episodes of whatever series ids exist
    for t in titles + stitles:
        mid = str(t["id"])
        for mod in ("vod", "series"):
            seasons = [{"id": "s%d" % k, "name": R.choice(["Season %d" % k, "S%d" % k, "", "Season"]), "is_season": 1} for k in range(1, R.randint(1, 3) + 1)]
            if R.random() < .3: seasons = [{"id": "s1", "name": "Season 2", "series": [1, 2], "cmd": "ffmpeg http://e.tv/1", "season_number": R.choice([0, 2, "3"])}]
            if R.random() < .15: seasons = [{"id": mid, "name": "me", "series": [1, 2]}] + seasons
            routes += pageify(mod, "get_ordered_list", seasons, {"movie_id": mid, "season_id": "0"}, 5, True, False, False)
            for s in seasons:
                eps = [{"id": R.choice([str(900 + k), "e%d" % k, ""]), "name": R.choice(NAMES), "series_number": R.choice([k, str(k), 0]), "cmd": R.choice(["", "/media/e%d.mpg" % k, "ffmpeg http://e.tv/%d.mkv" % k]),
                        "time": 45, "added": "2023-01-02 03:04:05", "screenshot_uri": R.choice(["", "e.jpg"]), "description": "d"} for k in range(1, R.randint(0, 3) + 1)]
                routes += pageify(mod, "get_ordered_list", eps, {"movie_id": mid, "season_id": str(s["id"])}, 5, False, False, False)
    for k in range(1, 5):
        routes.append(rt("vod", "get_ordered_list", [R.choice([S({"data": [{"cmd": "ffmpeg http://f.tv/%d.mkv" % k}, {"name": "x"}]}), S({"data": []}), {"status": 404, "body": ""}, {"fail": "Timeout"}])], {"episode_id": R.choice(["", "e%d" % k, str(900 + k)]), "p": "1"}))
    # ---- links ----
    cmds = [c["cmd"] for c in chans] + [t["cmd"] for t in titles + stitles] + ["/media/%d.mpg" % k for k in range(500, 510)] + ["ffmpeg http://e.tv/%d.mkv" % k for k in range(1, 4)] + ["ffmpeg http://e.tv/1", "/media/e1.mpg"]
    linkspec = lambda n: R.choice([S({"cmd": "ffmpeg http://play.tv/%d?token=a" % n}), S({"cmd": "http://play.tv/%d.m3u8 position:0" % n}), S({"cmd": ""}), S({"error": "limit"}), S({"cmd": 5}), S("http://x.tv/s"), S([]),
                                   {"status": 404, "body": ""}, {"status": 500, "body": ""}, {"fail": "Timeout"}, {"fail": "ConnectionError"}, S({"cmd": "nonsense"}), {"status": 401, "body": ""}])
    for kind in ("itv", "vod", "tv_archive"):
        for n, cm in enumerate(sorted(set(cmds))):
            if R.random() < .6: routes.append(rt(kind, "create_link", [linkspec(n), linkspec(n + 1)], {"cmd": cm}))
        routes.append(rt(kind, "create_link", [linkspec(99)]))
    # ---- guide and archive ----
    def progs(day0):
        out = []; t = day0 + R.randint(0, 3000)
        while t < day0 + DAY and len(out) < 6:
            d = R.choice([1800, 3600, 5400]); p = {"id": str(R.randint(1, 99999)), "name": R.choice(NAMES), "descr": R.choice(["", "about", None, "é"]), "start_timestamp": t, "stop_timestamp": t + d}
            r = R.random()
            if r < .15: del p["start_timestamp"]; del p["stop_timestamp"]; p["time"] = stamp_str(t); p["time_to"] = stamp_str(t + d)
            elif r < .2: p["start_timestamp"] = str(t); p["duration"] = d; del p["stop_timestamp"]
            if R.random() < .5: p["mark_archive"] = R.choice([0, 1, "1"])
            if R.random() < .2: p["real_id"] = "r%d" % t
            if R.random() < .1: p["cmd"] = "auto /media/%s.mpg" % p["id"]
            out.append(p); t += d + R.choice([0, 0, 600])
        return out
    routes.append(rt("itv", "get_short_epg", [R.choice([S({"data": progs(int(c["wall0"]) // DAY * DAY)}), S([]), S({"data": []}), {"status": 404, "body": ""}])]))
    for off in range(-8, 3):
        day0 = (int(c["wall0"]) // DAY + off) * DAY
        import datetime
        ds = datetime.datetime.fromtimestamp(day0, datetime.timezone.utc).strftime("%Y-%m-%d")
        if R.random() < .85:
            routes += pageify("epg", "get_simple_data_table", progs(day0), {"date": ds}, R.choice([3, 14]), R.random() < .5, False, False)
        else:
            routes.append(rt("epg", "get_simple_data_table", [R.choice([{"status": 404, "body": ""}, {"status": 500, "body": ""}, {"fail": "Timeout"}, {"status": 200, "body": "x"}])], {"date": ds}))
    c["routes"] = routes
    # ---- disk seeds ----
    seed = []
    if c["use_cache"]:
        if R.random() < .4: seed.append({"key": ["itv_all"], "data": [{"num": 1, "name": "Old", "stream_type": "live", "stream_id": 100, "stream_icon": "", "epg_channel_id": "old.1", "category_id": "1", "_cmd": "ffmpeg http://old/1"}], "mtime": c["wall0"] - R.choice([100, 400, 90000])})
        if R.random() < .3: seed.append({"key": ["known_links"], "data": [["v500", {"cmd": "/media/500.mpg"}], ["e901", {"cmd": "ffmpeg http://e.tv/1"}], ["e902", {"module": "vod", "movie_id": "m1", "season_id": "s1", "episode_id": "e1"}], ["e903", {"cmd": "x", "series": 3}], "junk", ["e904", 5]], "mtime": c["wall0"] - 50})
        if R.random() < .2: seed.append({"key": ["vod", "list", "*"], "data": [{"num": 1, "name": "Old film", "stream_id": 500, "stream_icon": "", "rating": "", "added": "0", "category_id": "10", "container_extension": "mp4", "custom_sid": "", "direct_source": "", "_cmd": "/media/500.mpg", "_info": {"plot": "p"}}], "mtime": c["wall0"] - 1000})
    c["seed"] = seed
    # ---- ops ----
    ops = []
    pool = [["authenticate"], ["account_info"], ["live_categories"], ["live_streams", None], ["live_streams", R.choice(["1", "2", 3, "9"])], ["vod_categories"], ["vod_streams", None], ["vod_streams", R.choice(["10", 11, "", "99"])],
            ["series_categories"], ["series_list", None], ["series_list", R.choice(["20", "10"])], ["vod_info_n", R.randint(0, 5)], ["series_info_n", R.randint(0, 5)], ["live_url_n", R.randint(0, 8)], ["vod_url_n", R.randint(0, 8)],
            ["episode_url_n", R.randint(0, 4), R.randint(0, 4)], ["episode_url", R.choice(["e901", "e902", "901", 902, 903, "nothing"])], ["vod_url", R.choice([500, "501", "7"])], ["live_url", R.choice([100, "101", "zz"])],
            ["forget_link_n", R.randint(0, 5)], ["link_ready_n", R.choice(["live_url", "vod_url", "episode_url", "other"]), R.randint(0, 5)], ["short_epg_n", R.randint(0, 5), R.choice([8, 3])], ["epg_table_n", R.randint(0, 5)],
            ["archive_table_n", R.randint(0, 5), R.choice([0, 2, 7, 12, -3])], ["archive_link_n", R.randint(0, 5), -R.randint(0, 6 * DAY), R.choice(["none", "plus", "bad"])], ["archive_programme_n", R.randint(0, 5), -R.randint(0, 3 * DAY), R.choice(["none", "plus"])],
            ["clear_list_cache"], ["advance", R.choice([1, 5, 31, 400, 2000]), R.choice([None, 0, 1, 400])], ["reopen"], ["timeshift_n", R.randint(0, 5)], ["xmltv"], ["get_refetch"], ["live_url_n", R.randint(0, 8)], ["vod_url_n", R.randint(0, 8)]]
    for _ in range(R.randint(5, 24)):
        op = R.choice(pool)
        if op[0] == "advance": op = ["advance", op[1], op[1] if op[2] is None else op[2]]
        ops.append(op)
    c["ops"] = ops
    return c


cases = [case(i) for i in range(N)]
json.dump(cases, open("stalkernet_cases.json", "w"), ensure_ascii=False)
print(len(cases), "scenarios")
