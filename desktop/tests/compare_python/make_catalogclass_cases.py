"""Scenarios for the Catalog class (part 1): a playlist as plain data, a list of calls, and the stores' starting state."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "20261220")))
NAMES = ["BBC One HD", "bbc two", "ITV 1", "Sky \u03a3\u03c0\u03bf\u03c1\u03c4 \u03a3\u0391\u03a3", "\u0130stanbul TV", "\u039f\u0394\u039f\u03a3", "\u041a\u0430\u043d\u0430\u043b \u041e\u0434\u0438\u043d",
         "CNN", "ESPN 2", "### UK ###", "=== X ===", "Film4", "  padded  ", "", None, 123, "\u00dcn\u00efcode \u00c0\u00c9", "\u0391\u03a3", "\u0391\u03a3 \u0391\u03a3.", "Stra\u00dfe TV",
         "FIVE", "Sky Sports Main Event", "UK | Sky Cinema", "Sky   Cinema Action", "sky cinema", "A\u00a0B", "tab\there", "Zed", "alpha", "Beta"]
FILM = ["The Matrix", "matrix reloaded", "Die Hard", "A Beautiful Mind", "\u00c0 bout de souffle", "Stra\u00dfe des Todes", "\u0391\u03a3 \u03a4\u0397\u03a3 \u03a3\u03a3", "The Lord of the Rings", "  Spaced  ", "", None, "ROCKY", "Rocky II", "Up", "\u0130kinci", "Heat"]
UNIQUE = {"real": 0}
def ident(i):
    c = R.random()
    if c < .72: return i
    if c < .80: return str(i)
    if c < .84: return "ch%d" % i
    if c < .87: return float(i)
    if c < .89: return " %d " % i
    if c < .91: return None
    if c < .93: return ""
    return i
def catid(k):
    c = R.random()
    return k if c < .3 else str(k) if c < .9 else None
def live_rows(ncat, n):
    rows = []
    for i in range(n):
        r = {"stream_id": ident(1000 + i), "name": R.choice(NAMES), "category_id": catid(R.randint(1, ncat)),
             "num": R.choice([R.randint(1, 30), R.randint(1, 30), R.randint(1, 30), str(R.randint(1, 20)), 0, None, -3, "x", 2.0, True]),
             "stream_icon": R.choice(["http://i/%d.png" % R.randint(1, 8), "", None, "http://i/a.png"])}
        if R.random() < .3: r["tv_archive"] = R.choice([0, 1, "1"]); r["tv_archive_duration"] = R.choice([3, "7", None])
        if R.random() < .05: del r["name"]
        if R.random() < .03: r = R.choice(["junk", 5, None, [1]])
        rows.append(r)
        if R.random() < .1: rows.append(dict(rows[-1]) if isinstance(rows[-1], dict) else rows[-1])
    return rows
def cats(n, kind="live"):
    out = []
    for k in range(1, n + 1):
        c = {"category_id": R.choice([k, str(k), str(k)]), "category_name": R.choice(["News", " Sport ", "UK | Entertainment", "\u0391\u03a3 Kids", None, "", "Movies %d" % k, "Zz"])}
        if R.random() < .1: del c["category_name"]
        if R.random() < .08: c["category_id"] = R.choice([None, "", 0])
        out.append(c)
    return out
ART = ["https://image.tmdb.org/t/p/w92/abc.jpg", "http://x/p.jpg", "", None, "https://image.tmdb.org/t/p/original/z.png", "HTTPS://IMAGE.TMDB.ORG/T/P/H500/q.jpg"]
def vod_rows(kind, ncat, n):
    key = "stream_id" if kind == "movies" else "series_id"
    rows = []
    for i in range(n):
        r = {key: ident(2000 + i), "name": R.choice(FILM), "category_id": catid(R.randint(1, ncat)),
             "rating": R.choice(["7.5", 0, "0", "0.0", None, 5.5, "", " 8 ", "x"]),
             "year": R.choice(["1999", "2005-01-01", None, "", 2001, "20"]), "plot": R.choice(["", "A plot", None]),
             "container_extension": R.choice(["mkv", "mp4", "", None]),
             "cast": R.choice(["A, B", None]), "genre": R.choice(["Drama", "", None]),
             "backdrop_path": R.choice([["http://b/1.jpg", "http://b/2.jpg"], "http://b/s.jpg", [], None]),
             "episode_run_time": R.choice(["90", 0, None, "x", 45.5, "120"])}
        r["stream_icon" if kind == "movies" else "cover"] = R.choice(ART)
        if R.random() < .15: r["releaseDate"] = "2010-05-05"
        if R.random() < .1: r["director"] = "D"
        if R.random() < .04: r = R.choice(["junk", None, 7])
        rows.append(r)
    return rows
def info_block():
    i = {}
    for k, v in (("plot", ["P", "", None]), ("description", ["D", None]), ("cast", ["X, Y", None]), ("actors", ["Q", None]), ("director", ["Dir", None]),
                 ("genre", ["Sci-Fi", None]), ("duration_secs", [5400, "7200", 0, None, "x", 59]), ("duration", ["01:30:00", None, 90]),
                 ("backdrop_path", [["b1", "b2"], "b", [], None]), ("rating", ["8.1", 0, None, "5"]),
                 ("releasedate", ["1999-03-31", "2010", None, "1999"]), ("release_date", ["2001-01-01", None]),
                 ("youtube_trailer", ["dQw4w9WgXcQ", "https://y/t", "bad id!", None, ""]), ("trailer", ["abcdefg", None]),
                 ("country", ["US", None]), ("age", ["PG", None]), ("mpaa_rating", ["R", None]), ("o_name", ["The Matrix", "matrix", "Stra\u00dfe", "STRASSE", None]),
                 ("video", [{"width": 1920, "height": 1080, "codec_name": "h264"}, {"width": "3840", "height": "2160"}, None, "x"]),
                 ("audio", [{"codec_name": "ac3", "channels": 6, "bit_rate": "384"}, None]), ("bitrate", [4200, "3000", None, 0])):
        if R.random() < .5: i[k] = R.choice(v)
    return i
def vod_info():
    c = R.random()
    if c < .06: return None
    if c < .1: return ["list"]
    d = {"info": R.choice([info_block(), info_block(), {}, None, "x"]), "movie_data": R.choice([{"container_extension": "mkv", "added": "1600000000"}, {"added": "x"}, {}, None, "", {"container_extension": ""}, "bad", 0])}
    if R.random() < .1: del d["movie_data"]
    if R.random() < .05: del d["info"]
    return d
def ep(i):
    e = {"id": R.choice([3000 + i, str(3000 + i), None, "e%d" % i]), "title": R.choice(["Pilot", "", None, "T%d" % i]),
         "episode_num": R.choice([i, str(i), None, 0, "x"]), "season": R.choice([None, 1, "2", 0, "y"]), "container_extension": R.choice(["mkv", "mp4", None, ""]),
         "info": R.choice([{"plot": "p", "movie_image": "https://image.tmdb.org/t/p/w92/e.jpg", "duration": "45:00", "releasedate": "2020-01-01X"}, {"overview": "o"}, {}, None, "bad", {"cover_big": "http://cb/1.jpg", "air_date": "2019-02-03"}, info_block()])}
    if R.random() < .05: e = R.choice(["x", None, 3])
    return e
def series_info():
    c = R.random()
    if c < .05: return None
    if c < .08: return "bad"
    t = R.random()
    if t < .5: eps = {str(s): [ep(i) for i in range(R.randint(0, 4))] for s in R.sample(range(0, 5), R.randint(0, 3))}
    elif t < .8: eps = [[ep(i) for i in range(R.randint(0, 3))] for _ in range(R.randint(0, 3))]
    elif t < .9: eps = R.choice([None, "x", 5, {}, []])
    else: eps = {"1": R.choice(["bad", None, [ep(1)]]), "x": [ep(2)]}
    return {"info": R.choice([{"cover": "http://c/1.jpg", "youtube_trailer": "abcdefghij", "genre": "G", "cast": "C", "releaseDate": "2012-12-12", "rating": "7"}, {"backdrop_path": ["http://bb/1.jpg"]}, {}, None, {"backdrop_path": []}]), "episodes": eps}
def chan_arg(row):
    return {"$chan": row}
def scenario():
    ncat = R.randint(2, 6)
    live = live_rows(ncat, R.randint(0, 40))
    d = {"live_categories": cats(ncat), "live_streams": live, "vod_categories": cats(4), "series_categories": cats(3),
         "vod_streams": vod_rows("movies", 4, R.randint(0, 25)), "series_list": vod_rows("shows", 3, R.randint(0, 20)),
         "vod_info": {}, "series_info": {}, "fail": []}
    if R.random() < .1: d["live_categories"] = None if R.random() < .5 else []
    if R.random() < .1: d["vod_categories"] = []; d["vod_categories_after"] = cats(2)
    if R.random() < .06: d["vod_streams"] = R.choice([None, {"a": 1}, "x"])
    for r in d["vod_streams"] if isinstance(d["vod_streams"], list) else []:
        if isinstance(r, dict) and R.random() < .8: d["vod_info"][str(r.get("stream_id"))] = vod_info()
    for r in d["series_list"]:
        if isinstance(r, dict) and R.random() < .8: d["series_info"][str(r.get("series_id"))] = series_info()
    if R.random() < .25: d["fail"] = R.sample(["live_categories", "live_streams", "vod_streams", "series_list", "vod_info", "series_info", "vod_categories", "series_categories"], R.randint(1, 2))
    if R.random() < .3:
        d["saved"] = True
        d["saved_vod_streams"] = R.choice([d["vod_streams"] if isinstance(d["vod_streams"], list) else [], [], None])
        d["saved_series_list"] = R.choice([d["series_list"], [], None])
    pool = [r for r in live if isinstance(r, dict) and r.get("stream_id") is not None]
    init = {}
    if R.random() < .6:
        groups = {"all": [x for x in R.sample(pool, min(len(pool), R.randint(0, 5)))]}
        for g in R.sample(["Sport", "News", "kids", "Movies", "Zed"], R.randint(0, 3)): groups[g] = R.sample(pool, min(len(pool), R.randint(0, 4)))
        init["favorites"] = json.dumps(groups)
    if R.random() < .6:
        hist = []
        for r in R.sample(pool, min(len(pool), R.randint(0, 6))):
            e = {"name": r.get("name"), "stream_icon": r.get("stream_icon"), "_url": "http://h/live/%s.ts" % r.get("stream_id"), "_key": r.get("stream_id"), "_kind": R.choice(["live", "live", "movie", "episode"]),
                 "_watched_at": "2026-01-01T00:00:00"}
            if R.random() < .7: e["stream_id"] = r.get("stream_id")
            if R.random() < .5: e["num"] = r.get("num")
            hist.append(e)
        init["history"] = json.dumps(hist)
    for k, kind, idk in (("movie_favorites", "movies", "stream_id"), ("series_favorites", "shows", "series_id")):
        if R.random() < .6:
            src = [r for r in d["vod_streams" if kind == "movies" else "series_list"] if isinstance(r, dict) and r.get(idk) is not None] if isinstance(d["vod_streams" if kind == "movies" else "series_list"], list) else []
            groups = {"all": R.sample(src, min(len(src), R.randint(0, 4)))}
            if R.random() < .4: groups["extra"] = R.sample(src, min(len(src), R.randint(0, 3)))
            init[k] = json.dumps(groups)
    ops = []
    def live_ch():
        r = R.choice(pool) if pool and R.random() < .85 else {"stream_id": R.randint(1, 5), "name": "Made up", "num": 3}
        return chan_arg(r)
    def vod_item(kind):
        movies = kind == "movies"
        src = d["vod_streams" if movies else "series_list"]
        src = [r for r in src if isinstance(r, dict)] if isinstance(src, list) else []
        r = R.choice(src) if src else {"stream_id": 1, "series_id": 1, "name": "x"}
        idk = "stream_id" if movies else "series_id"
        it = {"id": r.get(idk), "kind": "movie" if movies else "series", "name": r.get("name"), "icon": R.choice(["http://i", ""]), "ext": R.choice(["mkv", "", None]), "plot": "p", "rating": R.choice(["7", ""]), "year": "1999", "genre": "g"}
        if R.random() < .15: del it[R.choice(["name", "icon", "ext", "plot"])]
        if R.random() < .05: del it["id"]
        return it
    cat_ids = [str(c.get("category_id") or "") for c in d["live_categories"] or [] if isinstance(c, dict)] + ["", "99"]
    words = ["bbc", "Sky", "cinema", "sky cin", "  ", "", "ΑΣ", "σ", "ς", "i\u0307", "İ", "strasse", "stra\u00dfe", "ro", "the", "matrix", "uk", "zz"]
    for _ in range(R.randint(8, 30)):
        c = R.random()
        kind = R.choice(["movies", "shows"])
        if c < .06: ops.append(["categories"])
        elif c < .1: ops.append(["initial_category", R.randint(0, 8)])
        elif c < .2: ops.append(["channels", R.choice(cat_ids + ["__fav__", "__recent__", "__fav__:Sport", "__fav__:nope", 5])])
        elif c < .23: ops.append(["url", R.choice([1000, "x", 5])])
        elif c < .27: ops.append(["live_index"])
        elif c < .3: ops.append(["live_counts"])
        elif c < .33: ops.append(["category_logos", R.choice(cat_ids)] + ([R.randint(1, 3)] if R.random() < .3 else []))
        elif c < .4: ops.append(["search", R.choice(words)] + ([R.randint(1, 4)] if R.random() < .3 else []))
        elif c < .43: ops.append(["totals"])
        elif c < .45: ops.append(["library_check"])
        elif c < .51: ops.append(["search_vod", kind, R.choice(words)] + ([R.randint(1, 4)] if R.random() < .3 else []))
        elif c < .54: ops.append(["vod_categories", kind])
        elif c < .57: ops.append([R.choice(["vod_fav_ids", "vod_fav_items"]), kind])
        elif c < .6: ops.append(["vod_fav_toggle", kind, vod_item(kind)])
        elif c < .65: ops.append(["vod_items", kind, R.choice(["1", "2", "", "3", "99"])])
        elif c < .68: ops.append(["vod_detail", vod_item("movies")] if R.random() < .9 else ["vod_detail", vod_item("shows")])
        elif c < .7: ops.append(["series_meta", vod_item("shows")])
        elif c < .74: ops.append(["episodes", R.choice([r.get("series_id") for r in d["series_list"] if isinstance(r, dict)] or [1])])
        elif c < .75: ops.append(["trailers"])
        elif c < .77: ops.append([R.choice(["vod_url", "episode_url"]), R.choice([5, "7"]), R.choice(["", "mkv"])])
        elif c < .79: ops.append(["favourite_ids"])
        elif c < .82: ops.append(["toggle_favourite", live_ch()])
        elif c < .84: ops.append([R.choice(["fav_lists", "last_played"])])
        elif c < .86: ops.append([R.choice(["fav_items", "fav_channels"]), R.choice(["all", "Sport", "News", "", "nope"])])
        elif c < .88: ops.append(["fav_lists_of", live_ch()])
        elif c < .9: ops.append(["fav_toggle_in", live_ch(), R.choice(["all", "Sport", "News", "kids"])])
        elif c < .92: ops.append(["fav_new", R.choice(["", "", "  Ne   w ", "sport", "Sport", "NEWS", "x y"])])
        elif c < .93: ops.append(["fav_rename", R.choice(["Sport", "News", "all", "kids", "nope"]), R.choice(["Fresh", "  Fr  esh ", "", "news", "KIDS", "Sport"])])
        elif c < .94: ops.append(["fav_delete", R.choice(["Sport", "News", "all", "kids", "nope"])])
        elif c < .96:
            g = R.choice(["all", "Sport", "kids"]); ids = [r.get("stream_id") for r in pool]
            ops.append(["fav_shift", g, R.choice(ids + ["zz"]) if ids else "zz", R.choice([-1, 1, 3, -4, 0])])
        elif c < .97:
            ids = [r.get("stream_id") for r in pool]; ops.append(["fav_remove_many", R.choice(["all", "Sport", "News"]), R.sample(ids, min(len(ids), 3)) + [R.choice([1, "q"])]])
        elif c < .98:
            ids = [r.get("stream_id") for r in pool]; ops.append(["fav_move_many", R.sample(ids, min(len(ids), 3)), R.choice(["all", "Sport", "News"]), R.choice(["all", "Sport", "Fresh", "News"])])
        elif c < .99: ops.append(["record_play", live_ch()])
        else: ops.append(R.choice([["advance", R.choice([1, 100, 700, 1000, 11000])], ["set", "show_recent", R.choice([True, False])], ["set", "live_fmt", R.choice(["ts", "m3u8"])]]))
        if R.random() < .12: ops.append(["advance", R.choice([1, 100, 700, 1000, 11000])])
    return {"data": d, "init": init, "t0": R.choice([1000000.0, 1700000000.0]), "ops": ops,
            "nofavs": R.random() < .05, "nohist": R.random() < .05, "nomovie": R.random() < .1}
cases = [scenario() for _ in range(int(os.environ.get("CASES", "900")))]
json.dump(cases, open("__WORK__/catalogclass_cases.json", "w"), ensure_ascii=False)
print(len(cases), "scenarios,", sum(len(c["ops"]) for c in cases), "calls")
