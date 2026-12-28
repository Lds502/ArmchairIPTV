import json, random
random.seed(7)
C = []
def add(fn, *args): C.append({"fn": fn, "args": list(args)})
# --- guide time blocks
progs = [{"title": "A", "start": 1000, "stop": 2500}, {"title": "B", "start": 2400, "stop": 4000, "desc": "x"}, {"title": "C", "start": 6000, "stop": 9000},
         {"title": "Z", "start": 100, "stop": 900}, {"title": "L", "start": 8000, "stop": 20000}, {"title": "same", "start": 1000, "stop": 1100}]
for lo, hi in [(0, 12000), (1500, 7000), (1000, 1000), (5000, 5001), (-100, 30000), (3000, 2000)]:
    add("fill_gaps", progs, lo, hi)
add("fill_gaps", [], 0, 100); add("fill_gaps", [], 100, 100)
blocks_in = [{"title": "A", "start": 0, "stop": 3000, "bs": 0, "gap": False}, {"title": "No information", "start": 3000, "stop": 9000, "bs": 3000, "gap": True},
             {"title": "C", "start": 9000, "stop": 9900, "bs": 9000, "gap": False}, {"title": "No information", "start": 9900, "stop": 10200, "bs": 9900, "gap": True}]
for t in [0, 100, 2999, 3000, 3001, 4800, 5000, 8999, 9000, 9500, 9900, 10100, 10200, 99999, -5]:
    for d in (-1, 1):
        add("block_index", blocks_in, t); add("step_cursor", blocks_in, t, d)
add("step_cursor", [], 5, -1); add("step_cursor", [], 5, 1); add("block_index", [], 5)
for ts in [0, 1799, 1800, 1801, 3600.5, 1.7e9, 1767225599.9, -1, -1800, -1801.5]: add("half_hour", ts)
# --- divider / ids / channels
for n in ["###### UK ######", "---", "--", "  ***x", "=== a", "~~~", "-_-", "abc", "", "  ", "a---", "\u2500\u2500\u2500", "  ### "]: add("is_divider", n)
rows = [{"stream_id": 5, "num": 3, "name": " BBC One ", "stream_icon": "http://i"}, {"stream_id": "12", "num": "7", "name": None}, {"stream_id": "abc", "name": "X"},
        {"stream_id": None, "name": "no id"}, {"stream_id": "", "name": "empty id"}, {"stream_id": 4.7, "num": 2.9, "name": 12.5}, {"stream_id": True, "name": ["a", "b"]},
        {"stream_id": " 8 ", "num": " 1_0 ", "name": "###### X ######"}, {"stream_id": 9, "num": "x", "name": "N"}, "not a dict", None, 5, {"stream_id": 0, "name": ""},
        {"stream_id": "007", "num": -3, "name": "Neg", "stream_icon": None}, {"stream_id": 3, "num": 0, "name": {"k": "v"}}, {"stream_id": "1__0"}, {"stream_id": "+4", "num": "+2"},
        {"stream_id": 10, "name": "caf\u00e9 \u2605"}, {"stream_id": 1e3, "name": 1e22}, {"stream_id": 2, "name": 0.00001}]
for r in rows: add("chan_of", r)
add("rebase_nums", [{"num": 2}, {"num": 3}, {"num": 0}, {"num": 5}]); add("rebase_nums", [{"num": 1}, {"num": 2}]); add("rebase_nums", [{"num": 0}]); add("rebase_nums", [])
add("rebase_nums", [{"num": 10}, {"num": 12}, {"num": 11}])
for n in [3, 0, 99, -1]: add("find_by_number", [{"num": 1}, {"num": 3}, {"num": 0}, {}], n)
cats = [{"id": 1, "name": "b"}, {"id": 2, "name": "A"}, {"id": 3, "name": "\u00c9cole"}, {"id": 4}, {"id": 5, "name": "a"}]
for m in ("az", "provider", ""): add("order_vod_cats", cats, m)
# --- fav ids
for v in ["__fav__", "__fav__:Sport", "__fav__x", 5, None, "x__fav__"]: add("is_fav_id", v)
# --- artwork addresses
urls = ["http://image.tmdb.org/t/p/w92/abc.jpg", "https://IMAGE.TMDB.ORG/t/p/W154/x.jpg", "http://image.tmdb.org/t/p/original/z.png", "http://image.tmdb.org/t/p/h300/z.png",
        "http://other/p/w92/a.jpg", "", "http://image.tmdb.org/t/p/w92", "http://image.tmdb.org/t/p/w/x", "http://image.tmdb.org/t/p/w92/a http://image.tmdb.org/t/p/w154/b",
        "http://image.tmdb.org/t/p/Original/z.png", "http://image.tmdb.org/t/p/w92x/a", "xhttp://image.tmdb.org/t/p/w92/a"]
for u in urls:
    add("art_url", u); add("art_url", u, "w300"); add("shrink_art", u); add("shrink_art", u, "backdrop")
# --- scrub
for t in ["http://h/get.php?username=bob&password=s3cret&type=m3u", "HTTP Error: PASSWORD=abc) and user=x'y", "GET http://h/live/bob/pw/12.ts failed", "/movie/u/p/1.mp4 and /series/a/b/2.mkv",
          "nothing here", "xusername=aa", "username=", "user=a&pass=b", "http://h/timeshift/u/p/60/2026-01-01:10-00/5.ts", "/live/u//x/", "/live/u/p", "mypass=1 pass=2", "Password=Zz9"]:
    add("scrub", t)
# --- mac, links, forms
for t in ["00:1a:79:12:34:56", "00-1A-79-12-34-56", "001a79123456", "00:1a:79:12:34", "00:1a:79:12:34:5g", "  00 1a 79 12 34 56 ", "00.1a.79.12.34.56", "", "zz", "00:1a:79:12:34:56:78", "00:1a:79:12:34:56!"]: add("normal_mac", t)
for t in ["", "http://a/x.xml", "http://a/x.xml http://b/y.xml", "http://a/x.xml,http://b/y.xml", "http://a/x.xml, https://b/y.xml;http://c/z", "http://a/x?p=1,2 http://b",
          "  http://a/x.xml \n http://b/y.xml  ", "http://a/x|http://b", "a, b", "http://a/x.xml ,,  ,http://b/y", "HTTP://a/x HTTPS://b/y", "http://a/x.xml, ftp://b/y"]: add("split_guide_links", t)
forms = [
 ["http://h:8080/get.php?username=u&password=p&type=m3u_plus"], ["host.example:8080", "user", "pw"], ["host.example", "", "pw"], ["", "u", "p"], ["http://h/player_api.php", "u", "p"],
 ["http://h/c/", "u", "p"], ["http://h/path/get.php/", "u", "p", "My name"], ["http://h/list.m3u8"], ["http://h/list.m3u", "", "", "", "m3u"], ["/home/me/list.m3u"], ["file:///tmp/a.m3u"],
 ["bad host", "u", "p"], ["has space", "u", "p", "", "m3u"], ["http://portal.example/c/", "", "", "", "stalker", "00:1a:79:12:34:56"], ["http://portal.example/c/", "", "", "", "stalker", "bad"],
 ["portal.example:8080/stalker_portal/c", "", "", "Mine", "stalker", "001A79123456"], ["", "", "", "", "stalker"], ["x", "u", "p", "", "weird"], ["http://h", "u", "p", "", "AUTO", "", " http://g/a.xml , http://g/b.xml ", "6h"],
 ["http://h", "u", "p", "", "xtream", "", "", "bogus"], ["http://h/Get.PHP", "u", "p"], ["http://user:pw@h:81/x", "u", "p"], ["  http://h/live/U/P/5.ts  "], ["http://h/x", "u", "p", "Name", "auto", "", "", "startup"],
 ["https://h.example/api/C", "u", "p"], ["http://a b/", "u", "p"], ["http://[::1]:80/", "u", "p"], ["http://h/get.php?username=u&password=p", "other", "otherpw", "N"]]
for f in forms: add("build_playlist", *f)
# --- clock offset and stream note
infos = [{"server_info": {"timestamp_now": 1700000000, "time_now": "2023-11-14 22:13:20"}}, {"server_info": {"timestamp_now": "1700000000", "time_now": "2023-11-15 00:13:20"}},
         {"server_info": {"timestamp_now": 1700000000, "time_now": "2023-11-14 17:43:20"}}, {"server_info": {"timestamp_now": 1700000000, "time_now": "2023-11-14 22:13"}},
         {"server_info": {"timestamp_now": 1700000000, "time_now": "garbage"}}, {"server_info": {"timestamp_now": "x", "time_now": "2023-11-14 22:13:20"}}, {"server_info": {}}, {}, None,
         {"server_info": {"timestamp_now": 1700000000, "time_now": "2023-11-15 12:13:20"}}, {"server_info": {"timestamp_now": 1700000000.5, "time_now": "2023-11-14 22:20:05"}},
         {"server_info": {"timestamp_now": 1700000000, "time_now": "2023-02-30 10:00:00"}}, {"server_info": {"timestamp_now": 1700000000, "time_now": " 2023-11-14 22:13:20"}},
         {"server_info": {"timestamp_now": 1700000000, "time_now": "2023-11-14 22:13:20 "}}, {"server_info": {"timestamp_now": 1700000000, "time_now": "2023-1-4 2:3:20"}},
         {"server_info": {"timestamp_now": 1700000000, "time_now": "2023-11-14 22:21:20"}}, {"server_info": {"timestamp_now": 1700000000, "time_now": "2023-11-14 22:28:50"}}]
for i in infos: add("server_clock_offset", i)
si = lambda url, port=None: {"server_info": {"url": url, "port": port}}
for api, info in [("http://h:8080", si("h", "8080")), ("http://h:8080", si("cdn.example", "80")), ("http://h", si("H", "80")), ("https://h", si("h", "443")), ("https://h", si("h", "")),
                  ("http://h:8080", si("http://h:8080/", "8080")), ("http://h", si("", "80")), ("http://h:99999", si("h", "1")), ("http://h:x", si("h", "1")), ("http://U:p@H:81", si("h", "81")),
                  ("http://[::1]:80", si("::1", "80")), ("http://h", {}), ("http://h", None), ("http://h:8080", si("other", None)), ("http://h:8080", si("h", None)), ("http://h:8080", {"server_info": {"url": 5, "port": 8080}})]:
    add("stream_note", api, info)
for u, p in [("udp://@239.1.1.1:1234", "router:4022"), ("rtp://239.1.1.1:5000", "http://router:4022/"), ("UDP://@239.1.1.1:1234", " r:1 "), ("http://x", "p:1"), ("udp://@a", ""), ("udp://", "p:1"),
             ("", "p:1"), ("udp://@h:1", "//p:1//"), ("rtp://@h:1\n", "p:1"), ("udp://h:1", "https://p:1/x")]:
    add("udp_proxy_url", u, p)
# --- content grouping
names = ["UK| SPORT", "US: NEWS", "[FR] CINEMA", "DE - KIDS", "UK \u2013 Movies", "UKR| Channels", "GB| X", "XX| FRANCE NEWS", "UK| UKRAINE", "UKRAINE| NEWS", "VI| Vietnam TV", "PLAIN", "UK|", "UK| ",
         "|UK| Sport", "( US ) NEWS", "LATAM | Cine", "MENA: Sport", "NORDIC|  Docu", "ABCDEFGHI| X", "ABCD| Sport HD", "AB CD| X", "uk| lower", "UK |SPORT", "UK:\nX", "UK|X\n", "UK|X\nY", "FRANCE| Sport", "US| US Open",
         "DE| GERMANY Sport", "TR| TURKEY", "UK|   - Sports - ", "\u00a0UK| nbsp", "IT: ITALIA", "ES| SPAIN-X"]
for n in names: add("split_country", n); add("classify", n)
for n in ["Premier League", "F1 Racing", "Formula 1", "xf1x", "F1", "the f1 channel", "CINEMA HD", "cinephile", "Box Office", "24/7 Simpsons", "Kids & Family", "Radio FM 1", "Film noir", "Science", "scienceworld",
          "Event 1", "events", "Prevent", "4K Ultra", "General Entertainment", "xxx", "Erotic", "\u00e9cole", "Doc\u00fa", "KELVIN \u212a", "\u0130stanbul", "Religion Islam", "PPV Boxing", "News 24", "Zzz"]:
    add("classify", n)
for c in ["UK", "US", "XX", "ABCDE", "ABC", "ABCD", "c:sports", "c:general", "c:24-7", "c:pay-per-view-events", "c:4k-uhd", "", "x"]: add("group_label", c)
for l in ["Sports", "Pay per view & events", "24/7", "4K & UHD", "General", "a--b", " x ", ""]: add("content_code", l)
catset = [{"id": i, "name": n} for i, n in enumerate(["__fav", "UK| SPORT", "UK| NEWS", "US| NEWS", "US| Movies", "FR| Cine", "Plain thing", "Zebra", "alpha", "DE| A", "DE| B", "DE| C", "Sports HD", "Movies 4K", "News Hub", "Kids Zone", "VI| X"])]
catset += [{"id": "__fav__", "name": "Fav"}, {"id": "__fav__:L", "name": "L"}, {"id": "__recent__", "name": "Recent"}, {"id": 99, "name": None}, {"id": 100}, {"id": 101, "name": "uk| after"}]
rowset = [c for c in catset if c["id"] != 100]
for by in ("country", "content"):
    for order in ("az", "size", "provider"):
        for pinned in ([], ["FR"], ["c:kids"], ["DE", "US"]):
            add("group_categories", catset, ["__recent__"], order, pinned, by)
            for opened in ["", "UK", "DE", "c:sports", "group:UK"]:
                add("category_rows", rowset, opened, True, ["__recent__"], order, pinned, by)
add("category_rows", rowset, "", False); add("category_rows", [], "UK"); add("group_categories", [], [], "az", [], "country"); add("group_categories", [{"id": 1, "name": "plain"}, {"id": 2, "name": "other"}], [], "az", [], "country")
# --- details
for v in ["dQw4w9WgXcQ", "http://x/y", "HTTPS://x", "short", "toolongtoolongtoolongtoolong", "has space1", "a-b_c-d_e", "", None, 12345678, "\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9", "ab\u2605cdef", " dQw4w9WgXcQ ", "x"*6, "x"*20, "x"*21]: add("trailer_url", v)
for v in [0, 59, 60, 3599, 3600, 3661, "7200", "7200.9", None, "", "abc", -50, 86400, 5400.5, True]: add("fmt_duration", v)
infos = [{"video": {"width": 1920, "height": 1080, "codec_name": "h264"}, "audio": {"codec_name": "ac3", "channels": 6}, "bitrate": 4200},
         {"video": {"width": 3840, "height": 2160, "codec_name": "HEVC"}, "audio": {"codec_name": "eac3", "channels": 8}, "bitrate": "900"},
         {"video": {"width": "1280", "height": "720", "codec_name": "weird"}, "audio": {"codec_name": "opus", "channels": 3}, "bitrate": 0}, {"video": {"width": 640, "height": 0}}, {"video": {"height": 480}},
         {"video": {"width": 0, "height": 0, "codec_name": "av1"}}, {"audio": {"channels": 2}}, {"audio": {"codec_name": "aac", "channels": 1}, "bitrate": 128}, {"bitrate": 999.9}, {"bitrate": 1000}, {},
         None, "x", {"video": [{"width": 1920, "height": 1080, "codec_name": "avc1"}], "audio": [{"codec_name": "mp3", "channels": 2}, {"codec_name": "aac"}]},
         {"audio": [{"codec_name": "aac", "channels": 2}], "audio_languages": "eng,fre", "subtitles": ["English", "und", {"language": "ger"}, {"tags": {"language": "spa"}}, {"title": "Dutch"}]},
         {"languages": "en/de;pl|xx", "subtitle_languages": "Swedish, fr, ABCD, welsh", "audio_language": "und,unk,none,0,n/a,null", "audio": {"codec_name": "dts", "channels": 6}},
         {"audio_tracks": [{"lang": "ita"}, {"languages": ["por", "tur"]}, {"name": "Arabic"}, "hin"], "subtitle_tracks": [{"tags": {}, "title": "Greek"}], "video": {"width": 1000, "height": 500}},
         {"video": {"width": 1920.0, "height": 800.5}}, {"subtitles": "o'neil mcdonald, \u00e9cole", "audio_languages": "jpn,KOR,Zho"}]
for inf in infos:
    for ext in ["mkv", "", "MP4"]: add("file_info", ext, inf); add("file_rows", ext, inf)
# --- vod rows
vrows = [{"stream_id": 1, "name": " Film ", "rating": "7.5", "year": "2020-05-01", "stream_icon": "http://image.tmdb.org/t/p/w92/a.jpg", "plot": "p", "container_extension": "mkv", "cast": "c", "director": "d", "genre": "g",
          "backdrop_path": ["http://b1", "http://b2"], "episode_run_time": "95"}, {"stream_id": "2", "rating": "0", "releaseDate": "1999"}, {"stream_id": 3, "rating": 8.2, "release_date": "2001-02-03", "episode_run_time": 120.5},
         {"stream_id": None}, {"stream_id": "x"}, "bad", {"stream_id": 4, "rating": "0.0", "year": "", "backdrop_path": "http://b"}, {"stream_id": 5, "rating": "abc", "backdrop_path": []},
         {"stream_id": 6, "rating": 5, "backdrop_path": ["", "http://second"], "name": 12, "episode_run_time": None}, {"stream_id": 7, "rating": "-1", "year": 2020}, {"stream_id": 8, "rating": " 6.04 ", "episode_run_time": "x"}]
for r in vrows:
    add("vod_row", r, True)
    if isinstance(r, dict):
        s_ = dict(r)
        if "stream_id" in s_: s_["series_id"] = s_.pop("stream_id")
        if "stream_icon" in s_: s_["cover"] = s_.pop("stream_icon")
        add("vod_row", s_, False)
    else:
        add("vod_row", r, False)
for v in [None, "", "x", ["", "a"], [], [None, 0, "b"], 5, ["  y  "], [[1]]]: add("first_of", v)
for v in ["7.5", "0", "-1", "abc", "", None, 7, 7.55, "7.55", " 8 ", "1e1", "nan", "inf", True]: add("clean_rating", v)
for v in [0, 86400, 86401, 1700000000, "1700000000", "x", None, 1.7e9, -5]: add("added_date", v)
json.dump(C, open("__WORK__/catalog_cases.json", "w"))
print(len(C), "cases")
