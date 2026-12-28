import json, random
random.seed(5)
C = []
def add(fn, *a): C.append({"fn": fn, "args": list(a)})
urls = ["", "  ", "host", "host:80", "http://h:80/c/", "http://h/c", "http://h/c/index.html", "http://h/stalker_portal/c/", "http://h/stalker_portal/c", "https://H.Example:8080/stalker_portal/",
        "http://h/portal.php", "http://h/server/load.php", "http://h/stalker_portal/server/load.php", "http://h/PORTAL.PHP", "http://h/a/b/c/d/e", "http://h/a/c/x/y", "http://h/C", "http://h/a/C/Index.html",
        "http://h/x/portal.php/", "HTTP://H/", "http://", "://x", "http://[::1]:80/c/", "http://[::1/c/", "http://h]/c/", "http://u:p@h/c/", "http://h/c?x=1", "http://h/c#f", "\thttp://h/c/\n", "ftp://h/c/", "h/stalker_portal",
        "http://h//c//", "http://h/stalker_portal/stalker_portal/c", "http://h/Stalker_Portal/c", "http://h/ab/cd", "http://h/c/a/b", "http://h/cc", "http://h/c/", "h:8080/c/", "http://h/portal.php/c"]
for u in urls: add("portal_endpoints", u)
for u in urls + ["http://h/stalker_portal/portal.php", "x/server/load.php", "x/server/load.php/", "x//"]: add("api_base", u)
for m in ["00:1a:79:12:34:56", "00-1A-79-12-34-56", "001a79123456", "  00:1a:79:12:34:5 ", "", "zz", "00:1a:79:12:34:56:78", "0 0:1a:79:12:34:56", "xx00:1a:79:12:34:56yy", "00.1a.79.12.34.56", "abc"]: add("normalize_mac", m)
for c in ["ffmpeg http://h/x", "auto http://h/x", "http://h/x y", "  ffmpeg   http://h/x ", "ffmpeg", "", None, "ffmpeg ", "a b c", "http://x", "ffmpeg\thttp://x", "ffmpeg http://x position:0", 5, "\u00a0auto\u00a0http://x"]: add("strip_cmd", c)
for u in ["http://h/x", "https://h/", "http://localhost/x", "http://127.0.0.1:80/", "http://LOCALHOST/", "ftp://h/x", "http:///x", "", "http://[::1]/", "http://[::1/", "rtsp://h/", "http://u:p@h:1/x", "http://h:abc/x", "HTTP://h/", " http://h/", "http://127.0.0.2/", "http:/h/"]: add("direct_url", u)
vals = [None, "", " 5 ", "5", "5.7", "-3", "x", 0, 1, 2.5, True, False, "1e2", "nan", "inf", "yes", "ON", "true", "TRUE", " 1 ", "٣", "12345678901", [], {}, [1], "0", "off", "00"]
for v in vals:
    for fn in ("text", "int", "float", "flag", "id"): add("st_" + fn, v)
for v in [[1, 2, 3], ["1", "x", 0, -2, "4.5"], None, "x", [], [None, True], {}]: add("numbers", v)
for t in ["", "x", "abc", "hello world", "é", "\u00ffx", "a" * 100, "ab"]: add("b64", t)
stamps = ["", None, "0", "1700000000", " 1700000000 ", "2024-03-05 12:34:56", "2024-03-05 12:34", "2024-03-05", "2024-3-5 1:2:3", "2024-02-30", "2024-13-01", "24-01-01", "2024-01-01 24:00:00", "2024-01-01 23:59:60", "2024-01-01 23:59:61",
          "2024-01-01T10:00:00", "2024-01-01 10:00:00 ", " 2024-01-01", "2024-01-01  10:00", "0000-01-01", "9999-12-31 23:59:59", "1970-01-01 00:00:00", "1969-12-31 23:59:59", "2024-02-29", "2023-02-29", "1700000000.5", "٢٠٢٤", 1700000000, 0]
for s in stamps: add("utc_stamp", s)
exps = stamps + ["25.12.2024", "25.12.2024 10:30", "25/12/2024", "December 25, 2024", "December 25, 2024, 10:30 PM", "December 25, 2024 10:30 pm", "december 25, 2024", "Dec 25, 2024", "25 December 2024", "25 dec 2024", "Sept 5, 2024",
        "December 25, 2024, 12:00 AM", "December 25, 2024, 12:00 PM", "December 25, 2024, 13:00 PM", "December 25, 2024, 0:30 AM", "May 5, 2024", "May 05, 2024", "5 May 2024", "31.12.2024 23:59", "1.1.2024", "32.12.2024",
        "December  25,  2024", "December 25,2024", "99999999999", "100000000", "100000001", "5", "unlimited", "Unlimited", "0000-00-00 00:00:00", "2099-01-01", "1999-06-30 12:00"]
for s in exps: add("expiry", s)
for n in [0, 1, 1700000000, -5, 4102444799, 253402300799, 253402300800, 10**12, 86399]: add("local", n)
for n in [-5, 0, 1, 59, 3600, 3661, 86399, 400000]: add("hms", n)
for c in ["http://h/x.mkv", "http://h/x.MP4?a=b.avi", "ffmpeg http://h/x.ts", "x", "", None, "http://h/x.m3u8", "http://h/a.b/c", "a.flv?x", "x.WEBM", "ffmpeg http://h/x.m4v ", "http://h/.mkv"]: add("container", c)
for r in [{}, {"rating_imdb": "7.5"}, {"rating_imdb": "0", "rating_kinopoisk": " 6.1 "}, {"rating": 8}, {"rating": "x", "rating_kinopoisk": "5"}, {"rating_imdb": None, "rating": 0.0}, {"rating": "nan"}, {"rating": "-3"}]: add("rating", r)
for s, se, n in [("123", 2, 5), ("abc", 1, 1), ("5", 2000, 20000), ("0", 0, 0), ("99999", 3, 4), ("", 1, 1), ("ü", 1, 2)]: add("episode_key", s, se, n)
rows = [{"is_season": 1}, {"is_season": "0"}, {"series": [1, 2], "id": "5"}, {"series": [1], "id": 7}, {"series": [1], "id": 7, "is_series": 1}, {"series": [], "id": 9}, {"series": "x", "id": 9}, {"series": [0], "id": "9"}, {"series": [2], "id": "9"}]
for r in rows: add("is_season", r, "7"); add("is_season", r, "9")
for r in [{}, {"is_episode": 1}, {"series_number": 0}, {"is_episode": "no", "series_number": None}, {"is_episode": "yes"}]: add("is_episode", r)
for r in [{}, {"tv_archive": 1}, {"archive": "yes", "tv_archive_duration": "72"}, {"enable_tv_archive": "1", "tv_archive_duration": 25}, {"tv_archive": 1, "tv_archive_duration": 0}, {"tv_archive": 1, "tv_archive_duration": "x"}, {"tv_archive": 1, "tv_archive_duration": 24}, {"tv_archive": 1, "tv_archive_duration": 1}, {"tv_archive": 0, "tv_archive_duration": 100}]: add("archive_days", r)
answers = ["auto http://h/archive/x.mpg", {"cmd": "ffmpeg http://h/a?x=1 position:0 media_len:3600"}, {"cmd": "http://h/a b c"}, {"cmd": "ffmpeg http://h/a position:0"}, {"cmd": "auto http://h/a  position:0 media_len:30  "},
           {"cmd": ""}, {"cmd": None}, {"cmd": 5}, None, 5, {}, "x", "auto /media/1.mpg", {"cmd": "auto http://h/x\tposition:0"}, {"cmd": "http://h/x position:http://y"}, {"cmd": "ffmpeg http://h/x pos_ition:0 b:1"}, {"cmd": "ffmpeg http://h/x position:"},
           {"cmd": "http://h/x a:b c d:e"}, {"cmd": "ftp://x/y"}, {"cmd": "ffmpeg h/x://y"}, {"cmd": "ffmpeg http://h/x\n"}, {"cmd": "ffmpeg http://h/x position:0\n"}, {"cmd": "ffmpeg http://h/a\u00a0b"}, {"cmd": "ffmpeg http://"}, {"cmd": "1http://x"}, {"cmd": "ffmpeg http://h/x Position:0 a1:2"}]
for a in answers: add("archive_address", a)
for r in [{}, {"cmd": "auto /media/9.mpg", "id": 9}, {"id": 12, "real_id": "5_1700"}, {"id": "", "real_id": "x"}, {"cmd": " c ", "id": "1", "real_id": "1"}, {"id": 0}, {"cmd": None, "id": None, "real_id": None}]: add("archive_cmds", r)
def prog(i):
    p = {}
    for k, vals in {"start_timestamp": [1700000000 + i * 1800, "0", None, "x", 0, str(1700000000 + i * 1800)], "time": ["2023-11-14 22:13:20", "", None, "x"], "stop_timestamp": [1700000000 + i * 1800 + 1800, 0, None, "", 1700000100],
                    "time_to": ["2023-11-14 23:13:20", None, "x"], "duration": [1800, "3600", None, -5, "x"], "id": [i, "p%d" % i, None], "name": ["Show %d" % i, " Ünï ", "", None], "descr": ["d", None, "é\nx"]}.items():
        if random.random() < .7: p[k] = random.choice(vals)
    return p
for _ in range(30): add("archive_rows", [prog(i) for i in range(random.randint(0, 14))])
add("archive_rows", [{"start_timestamp": 5}, "x"])
for _ in range(30):
    rs = []
    t = 1700000000
    for i in range(random.randint(0, 8)):
        d = random.choice([600, 1800, 3600]); rs.append({"start": t, "stop": t + d, "row": {"i": i}}); t += d + random.choice([0, 0, 300])
    add("pick_programme", rs, 1700000000 + random.randint(-500, 20000), random.choice([None, None, 1700000000 + random.randint(0, 20000)]))
# rows
ROOT = ["http://p.example:8080/stalker_portal", "http://h", "http://h/", "https://h:81/x/y"]
add("categories", {"data": [{"id": 1, "title": " Sport "}, {"id": "*", "title": "All"}, {"id": "", "title": "x"}, {"id": 5, "name": "N"}, {"id": "7"}, "junk", {"title": "noid"}, {"id": 8, "title": None, "name": None}, {"id": 0}, {"id": " 9 ", "title": 42}, None, 5]})
add("categories", [{"id": 1, "title": "x"}]); add("categories", {"data": "x"}); add("categories", None); add("categories", {"data": None})
def ch(i):
    c = {}
    for k, vals in {"id": [i, str(i), "a%d" % i, None, "", 0], "cmd": ["ffmpeg http://h/%d" % i, "", None], "cmds": [[{"url": "http://c/%d" % i}], [], None, ["x"], [{"url": None}], [{"nourl": 1}]], "tv_genre_id": [1, "2", "*", None, "x", " 3 ", 0],
                    "number": [i, "5", 0, None, "x", 2.5], "name": [" Ch %d " % i, "", None, "Ünï"], "logo": ["l.png", "/logos/x.png", "http://i/x.png", "", None, "a/b.png", " sp.png "], "xmltv_id": ["e%d" % i, None, ""],
                    "censored": [0, 1, "1", "yes", None], "tv_archive": [1, 0, "1", None], "archive": [0, 1, "yes"], "enable_tv_archive": [0, "on"], "tv_archive_duration": [0, 24, 72, "48", "x", 25]}.items():
        if random.random() < .75: c[k] = random.choice(vals)
    return c
for rt in ROOT:
    add("live_rows", rt, [ch(i) for i in range(25)] + ["junk", None, 5])
add("live_rows", "http://h", {"not": "list"}); add("live_rows", "http://h", None)
def title(i):
    v = {}
    for k, vals in {"id": [i, str(i), "a%d" % i, None, ""], "category_id": [1, "2", None, "", "*", "x"], "rating_imdb": ["7.5", "0", None, ""], "rating_kinopoisk": ["6.1", "x"], "rating": [8, "9.1", 0], "screenshot_uri": ["s.jpg", "/s.jpg", "http://i/s.jpg", "", None],
                    "cover": ["c.jpg", None], "poster": ["p.jpg", None], "added": ["2024-01-02 03:04:05", "1700000000", "", None, "x", "2024-01-02"], "cmd": ["ffmpeg http://h/x.mkv", "/media/%d.mpg" % i, "", None, "auto http://h/y.avi?t=1"],
                    "time": [90, "120", 0, None, "x", 61, 1.5], "year": ["2020", 2019, None, " 1999 "], "name": ["Film %d" % i, " x ", "", None], "o_name": ["Orig", None, ""], "description": ["d\n", None, " e "], "actors": ["a", None], "director": ["d", None],
                    "genres_str": ["g", None], "country": ["c", None], "age": ["16+", None], "censored": [0, 1, "yes"], "is_series": [0, 1, "1", None, "no"], "series": [[1, 2, 3], [], None, ["x"]]}.items():
        if random.random() < .7: v[k] = random.choice(vals)
    return v
for rt in ROOT[:2]:
    for module in ("vod", "series"):
        for cat in ("*", "5", "x"):
            add("title_rows", rt, module, cat, [title(i) for i in range(15)])
add("title_rows", "http://h", "vod", "*", [{"id": 1}, 5])
add("programmes", [prog(i) for i in range(12)] + [prog(3), "junk", None], "chan1"); add("programmes", None, "c"); add("programmes", {"x": 1}, "c")
for _ in range(10): add("programmes", [prog(random.randint(0, 5)) for _ in range(10)], "c%d" % random.randint(0, 9))
# series
def srow(i, kind):
    r = {}
    if kind == "season":
        for k, vals in {"id": [i, "s%d" % i, None, 0, "12"], "is_season": [1, "1", 0, None], "name": ["Season %d" % (i + 1), "Staffel 3", "Special", "", None, " Season ٣ "], "season_name": ["S", None], "season_number": [i + 1, 0, "4", None, "x"], "series": [[1, 2, 3], [], None], "cmd": ["ffmpeg http://h/s", None, ""]}.items():
            if random.random() < .75: r[k] = random.choice(vals)
    else:
        for k, vals in {"id": [100 + i, "e%d" % i, None, ""], "is_episode": [1, 0, None], "series_number": [i + 1, 0, "3", None], "episode_number": [i + 5, 0, None], "cmd": ["ffmpeg http://h/e.mkv", None, ""], "name": ["Ep", " x ", None, ""], "time": [45, "30", None],
                        "screenshot_uri": ["e.jpg", "/e.jpg", None, "http://x/e.jpg"], "description": ["d", None], "added": ["2024-01-02 03:04:05", None, "1700000000"]}.items():
            if random.random() < .75: r[k] = random.choice(vals)
    return r
for n in range(30):
    sid = random.choice(["12", "7", "abc"])
    show = random.choice([{}, {"name": "S", "cover": "c", "plot": "p", "_series": [1, 2, 3], "_cmd": "ffmpeg http://h/x.mkv", "category_id": "5", "series_id": 12, "rating": "7"}, {"_series": [], "name": "N", "extra": 1}, None, {"_series": ["x"], "_cmd": None}])
    seasons = [srow(i, "season") for i in range(random.randint(0, 5))]
    eps = {}
    for s in seasons:
        sidd = str(s.get("id") or "")
        eps[sidd] = [srow(i, "episode") for i in range(random.randint(0, 5))] if random.random() < .9 else []
    add("series_info", random.choice(ROOT[:2]), random.choice(["series", "vod"]), sid, show, {"0": seasons + [{"id": 55, "is_series": 1, "name": "page-of-series"}, {"series": [1]}], **eps})
for u in ['http://[::1]/x', 'http://[fe80::1%eth0]/', 'http://[fe80::1%]/', 'http://[fe80::1%a%b]/', 'http://[fe80::1%a/b]/', 'http://[1.2.3.4]/', 'http://[abc]/', 'http://[]/', 'http://[v1.x]/', 'http://[v1.]/', 'http://[vZ.x]/', 'http://[v.x]/', 'http://[vF.a.b]/', 'http://[::ffff:1.2.3.4]:80/', 'http://[1:2:3:4:5:6:7:8]/', 'http://[1:2:3:4:5:6:7:8:9]/', 'http://[::g]/', 'http://u:p@[::1]:8080/c/', 'http://[::1]x/', 'http://[2001:db8::1]', 'http://[ ::1]/', 'http://[::1 ]/', 'http://[::1]]/', 'http://[[::1]/', '[::1]', '[::1]:99', '[1.2.3.4]:80', '[bad]:80']:
    add("portal_endpoints", u); add("direct_url", u); add("api_base", u)
BIG = ["12345678901234567890", "9223372036854775807", "9223372036854775808", "-5", "0000000000000000000000000012", "99999999999999999999999999999999999999999999", "٣٣٣٣٣٣٣٣٣٣٣٣٣٣٣٣٣٣٣٣٣٣", "18446744073709551616"]
for b in BIG:
    add("st_id", b); add("st_id", " " + b + " ")
    for se, n in [(1, 1), (2, 5), (0, 0), (999, 9999), (-1, 3)]: add("episode_key", b, se, n)
add("live_rows", "http://h", [{"id": b, "tv_genre_id": b, "name": "x"} for b in BIG])
add("categories", [{"id": b, "title": "t"} for b in BIG])
add("title_rows", "http://h", "vod", "*", [{"id": b, "category_id": b} for b in BIG])
add("series_info", "http://h", "series", "99999999999999999999", {"_series": [1, 2], "_cmd": "x"}, {"0": []})
add("series_info", "http://h", "series", "12345678901234567890123456789012345", {"_series": [1, 2], "_cmd": "x"}, {"0": []})
json.dump(C, open("stalker_cases.json", "w")); print(len(C))
