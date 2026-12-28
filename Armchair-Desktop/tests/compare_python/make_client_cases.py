import json, time, calendar
def ts(y, mo, d, h, mi):                     # a local time as a Unix time (TZ is set by the runner)
    return int(time.mktime((y, mo, d, h, mi, 0, 0, 0, -1)))
cases = []
# ---- Xtream addresses
for srv in ["host:8080/", "https://h.example.com//", "http://h", "  http://padded ", "HTTP://UP.example", "h/"]:
    calls = [["live_url", "5", "ts"], ["live_url", "5", "m3u8"], ["live_url", "5", "other"], ["vod_url", "7", None], ["vod_url", "7", "mkv"], ["vod_url", "7", ""],
             ["episode_url", "8", None], ["episode_url", "8", "avi"]]
    for t in [ts(2026, 7, 1, 12, 30), ts(2026, 12, 19, 23, 59), ts(2026, 3, 29, 1, 30), ts(2026, 10, 25, 1, 30), ts(2026, 1, 1, 0, 0)]:
        calls.append(["timeshift_urls", "42", t, 30]); calls.append(["timeshift_urls", "x y", t, 120])
    cases.append({"kind": "xtream", "args": [srv, "us er", "pa&ss"], "calls": calls})
# ---- M3U
m3us = {
 "basic": '#EXTM3U url-tvg="http://guide.example/a.xml,http://guide.example/b.xml"\n#EXTINF:-1 tvg-id="bbc1.uk" tvg-name="BBC One" tvg-logo="http://l/1.png" group-title="UK, News",BBC One HD\nhttp://s/1.ts\n#EXTINF:-1 tvg-id="itv" group-title="UK, News",ITV\nhttp://s/2.ts\n#EXTINF:-1 group-title="Sport",Sky Sports\nhttp://s/3.m3u8?token=a&b=2\n',
 "catchup": '#EXTM3U x-tvg-url=" http://g/x.xml "\n#EXTINF:0 catchup="append" catchup-source="?utc=${start}&lutc=${now}" catchup-days="3" group-title="A",One\nhttp://s/a/1.m3u8\n#EXTINF:0 catchup="default" catchup-source="http://cu/{Y}/{m}/{d}/{H}-{M}-{S}/${duration}/${offset}" tvg-rec="5",Two\nhttp://s/a/2.ts?x=1\n#EXTINF:0 catchup-source="rel/path/{utc}-{utcend}.ts" timeshift="9",Three\nhttp://s/a/3.ts\n#EXTINF:0 catchup-days="soon",Four\nhttp://s/a/4.ts\n#EXTINF:0 catchup-type="shift" catchup-id="abc",Five\nhttp://s/a/5\n',
 "odd lines": '#EXTM3U\r\n\r\n#EXTINF:-1 tvg-id="a",\r\nhttp://s/blank-name.ts\r\n#EXTINF:-1 tvg-name="From attr",\r\nhttp://s/attr-name.ts\r\n#EXTVLCOPT:http-user-agent=x\r\n#EXTINF:-1,Has opt\r\n#EXTVLCOPT:http-referrer=y\r\nhttp://s/opt.ts\r\n#EXTINF:-1,Orphan\r\n#EXTINF:-1,Second wins\r\nhttp://s/second.ts\r\nhttp://s/no-extinf.ts\r\n   #EXTINF:5,Indented\r\n  http://s/ind.ts  \r\n',
 "quotes": '#EXTM3U\n#EXTINF:-1 tvg-id="un"balanced" group-title="G",Loose Parse\nhttp://s/q1.ts\n#EXTINF:-1 tvg-id="a" tvg-id="b" group-title="  Spaced  ",Dup attr\nhttp://s/q2.ts\n#EXTINF:-1 group-title="",Empty group\nhttp://s/q3.ts\n#EXTINF:  -1.5 tvg-id="z",Odd duration\nhttp://s/q4.ts\n#EXTINF:abc,No digits\nhttp://s/q5.ts\n#EXTINF:-1 no comma at all\nhttp://s/q6.ts\n',
 "unicode": '#EXTM3U\n#EXTINF:-1 group-title="Fran\u00e7ais",Canal+ S\u00e9ries \u2605\nhttp://s/u1.ts\n#EXTINF:-1 tvg-name="\u65e5\u672c" group-title="\u65e5\u672c",\nhttp://s/u2.ts\n',
 "flussonic": '#EXTM3U\n#EXTINF:-1 catchup-days="2",Fl1\nhttp://s/stream/index.m3u8?token=T\n#EXTINF:-1 catchup-days="2",Fl2\nhttp://s/stream/video.ts\n#EXTINF:-1 catchup-days="2",Fl3\nhttp://s/stream\n',
 "empty": '#EXTM3U\n# nothing here\n',
 "no newline at end": '#EXTM3U\n#EXTINF:-1,Last\nhttp://s/last.ts',
}
for name, text in m3us.items():
    now = 1_790_000_000
    st = ts(2026, 12, 19, 20, 0)
    calls = [["channels"], ["epg_url"], ["live_categories"], ["live_streams", None]]
    for sid in ["1", "2", "3", "4", "5", "0", "99", "x", "-1", "1.5", ""]:
        calls += [["live_url", sid], ["timeshift_urls", sid, st, 60]]
    calls.append(["live_streams", "News"]); calls.append(["live_streams", "UK, News"]); calls.append(["live_streams", "nope"])
    cases.append({"kind": "m3u", "name": name, "text": text, "now": now, "calls": calls})
# ---- links
links = ["http://h:80/get.php?username=U&password=P&type=m3u_plus", "http://h/player_api.php?username=U&password=P", "http://h/live/U/P/1.ts", "http://h/U/P/1",
 "http://h:9191/output/m3u", "http://h/list.m3u8", "http://h/List.M3U", "http://h/get.php?type=m3u_plus", "hostname", "", "   ", "http://h", "http://h/",
 "http://old-hosthttp://real/get.php?username=a&password=b", "my creds: http://real-host/live/a/b/5.ts", "http://h/get.php?username=u%40x&password=p%20q+r",
 "HTTP://H.EXAMPLE/LIVE/u/p/1.ts", "http://h/movie/u/p/12.mkv", "http://h/series/u/p/12.mp4", "http://h/timeshift/u/p/60/2026-12-01:10-00/55.ts",
 "http://h/get.php?username=&password=x", "http://h/get.php?USERNAME=u&PASSWORD=p", "http://h/a/b/c/d/e", "http://h/u/p/abc", "http://h/u/p/1.toolongext", "http://h/u/p/1.ts#frag",
 "https://user:pw@h.example:8443/live/u/p/9.m3u8?x=1", "ftp://h/u/p/1", "file:///tmp/a.m3u", "http://h/x?type=M3U", "http://h/x?a=1&type=m3u&b=2", "http://h/x.m3u?username=u&password=p",
 "  http://h/get.php?username=u&password=p  ", "http://h/get.php?username=u;password=p", "http://h/get.php?username=u&password=p&username=v", "http://h/get.php?username=%20&password=p",
 "http://a/get.php?username=a&password=b http://b/get.php?username=c&password=d", "no scheme.example/live/u/p/1.ts", "://x", "http://", "http:///u/p/1", "//h/u/p/1"]
for l in links: cases.append({"kind": "func", "name": "parse_xtream_url", "args": [l]}); cases.append({"kind": "func", "name": "detect_provider_link", "args": [l]})
for srcs in [[], ["/home/a/list.M3U"], ["C:\\x\\a.m3u8"], ["/x/y.txt"], ["http://h/get.php?username=u&password=p"], ["", "junk", "http://h/x.m3u"], [" /a/b.m3u "],
             ["ftp://h/a.m3u"], ["https://h/list"], ["file:///a.m3u", "http://h/live/u/p/1.ts"], ["HTTP://H/x.m3u8"]]:
    cases.append({"kind": "func", "name": "dropped_playlist", "args": [srcs]})
# ---- guide text and times
import base64
def b(s): return base64.b64encode(s.encode()).decode()
for t in [None, "", b("Hello"), b("Caf\u00e9 \u2605"), b("A &amp; B &lt;x&gt; &#233; &#x263A; &quot;q&quot; &nbsp;|"), b("  padded  "), "not base64!", "SGVsbG8", "SGVsbG8=", "SGVs bG8=\n", "====", "A", "AA==", "////", b("x")[:-1],
          base64.b64encode(b"\xff\xfe ok \xe2\x82").decode(), base64.b64encode(b"a\xc3\x28b").decode(), base64.b64encode(b"\xed\xa0\x80z").decode(), base64.b64encode(b"\xf0\x9f\x98\x80 ok").decode(),
          b("&unknownentity; &amp"), b("&#0; &#xD800; &#1114112; &#65;")]:
    cases.append({"kind": "func", "name": "b64", "args": [t]})
for e in [{"start_timestamp": "1700000000", "stop_timestamp": 1700003600}, {"start": "2026-12-19 10:00:00", "end": "2026-12-19 11:00"}, {"start": "2026-12-19 10:00", "end": "2026-12-19 11:00:30"},
          {"start_timestamp": "abc", "start": "2026-12-19 10:00:00", "stop_timestamp": "", "end": "2026-12-19 10:00:00"}, {}, {"start": "2026-12-19T10:00:00"}, {"start": "2026-12-19 10:00:00 "},
          {"start_timestamp": 0, "start": "2026-12-19 10:00:00"}, {"start_timestamp": "-5"}, {"start_timestamp": 1700000000.9}, {"start": "2026-7-4 9:05"}, {"end": "2026-13-45 10:00"},
          {"start_timestamp": None, "stop_timestamp": [1]}, {"start_timestamp": "1700000000", "end": 5}]:
    cases.append({"kind": "func", "name": "epg_times", "args": [e]})
json.dump(cases, open("__WORK__/client_cases.json", "w"))
print(len(cases), "cases")
