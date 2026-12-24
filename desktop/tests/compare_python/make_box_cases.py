import json, random
random.seed(11)
C = []
def add(fn, *a): C.append({"fn": fn, "args": list(a)})

# clean_text
texts = ["", None, 0, "None", " None ", "Hello  World", "\x86News\x87 at ten", "a\x8ab\r\nc", "x\x00y\x0bz\x1f", "tab\tsep\n\n\n\nend", "  lead\ntrail  ", "a\u00a0b\u2003c",
         "line1\n   line2  \n\n\n\nline3", "\r\n\r\nx\r\n", "Ünï", "\ufffe\uffff", 12, 3.5, True, "\x80\x9f", "a\n\n\nb\n\n\n\n\nc", "\u3000x\u3000"]
for t in texts:
    add("clean_text", t); add("clean_text", t, True)
# stable ids
add("stable_ids", ["a", "b", "a", "1:0:19:283D:3FB:1:C00000:0:0:0:", "", "ü", "x" * 50])
add("stable_ids", [str(i) for i in range(300)])
# normalize_server
for t in ["", "  ", "vuduo2", "vuduo2:80", "192.168.1.5", "192.168.1.5:8080", "http://box", "http://box/", "https://box:8443/tv/", "box/path//", "HTTP://BOX", " box ", "[::1]", "[::1]:8001", "http://[fe80::1]:9981/x?y=1#z", "user:pw@box", "http://u:p@box:81/p", "ftp://x", "box:99999", "://x", "a b"]:
    for port in (80, 8001, 9981, 0):
        add("normalize_server", t, port)
# with_login
for url in ["http://box/x", "http://u:p@box:81/p?q=1#f", "http://[::1]:80/", "box", "", "rtsp://box/live"]:
    for u, p in (("", ""), ("me", ""), ("me", "p@ss w:rd"), ("ü ser", "pw/1"), ("a@b", "c")):
        add("with_login", url, u, p)
for s in [0, 1, 86400, 1700000000, 4102444799, 951782400]:
    add("xmltv_time", s)
for v in [None, "", "5", "5.9", " 7 ", "x", "1e3", "-4", float("inf") if False else 1e3, True, "nan", [], {}, 0, 3.9, "1_0"]:
    add("number", v)
for s in [-5, 0, 1, 86400, 1700000000, 4102444799]:
    add("day", s)
# build_xmltv
chs = [["a&b", "A <&> B"], ["c\"d", "C'D"], ["x\ny", "n"], ["e", "E"]]
evs = []
for i in range(60):
    ch = random.choice(["a&b", "c\"d", "x\ny", "e", "zz"])
    st = random.choice([1700000000, 1700003600, 1700007200, 1700010800]) + random.choice([0, 0, 60])
    evs.append({"channel": ch, "start": st, "stop": st + random.choice([-10, 0, 600, 3600]),
                "title": random.choice(["T", "A & B", "<x>", "", "Ünï", "q\"q"]),
                **({"subtitle": random.choice(["S", "", "s<s"])} if random.random() < .5 else {}),
                **({"desc": random.choice(["D", "", "d&d"])} if random.random() < .5 else {}),
                **({"category": random.choice(["Cat", "", "a,b"])} if random.random() < .5 else {})})
add("build_xmltv", chs, evs); add("build_xmltv", [], []); add("build_xmltv", chs, evs[:5])
# take
def rnd_ch(i):
    r = {}
    if random.random() < .9: r["key"] = random.choice(["k%d" % random.randint(0, 12), "", None])
    if random.random() < .9: r["url"] = random.choice(["http://x/%d" % i, "", None])
    if random.random() < .9: r["name"] = random.choice(["Name %d" % i, "  \x86Spaced\x87  Name ", "", None, "None"])
    if random.random() < .6: r["icon"] = random.choice(["http://i/%d.png" % i, "", None])
    if random.random() < .6: r["epg_id"] = random.choice(["e%d" % i, "", None])
    if random.random() < .6: r["category"] = random.choice(["News", "Sport", "", None, "Radio / x"])
    if random.random() < .6: r["num"] = random.choice([1, 5, 0, -3, None, "7", 2.5, True, 12])
    return r
def rnd_rec(i):
    r = {}
    if random.random() < .9: r["key"] = random.choice(["/rec/%d.ts" % i, "", None, "dup"])
    if random.random() < .95: r["url"] = random.choice(["http://x/r%d" % i, "", None])
    r["title"] = random.choice(["Show %d" % i, "", None, "Show\x8a2"])
    r["plot"] = random.choice(["Plot\n\n\n\nmore", "", None, "a\x8ab"])
    r["channel"] = random.choice(["BBC", "", None])
    r["start"] = random.choice([1700000000, 0, -5, "1700000100", None, 5e10, 1700000000.7, "x", 4102444799, 1.0e20])
    r["secs"] = random.choice([0, 59, 3600, 3661, 90000, "120", None, "x", -4, 2.9])
    r["ext"] = random.choice(["ts", ".mkv", "", None, "..mp4", "mp4"])
    if random.random() < .3: r["icon"] = "http://i/%d" % i
    return r
for _ in range(40):
    add("take", [rnd_ch(i) for i in range(random.randint(0, 25))], [rnd_rec(i) for i in range(random.randint(0, 12))])
# guide_channels via take
add("guide", [rnd_ch(i) for i in range(30)])
# enigma2 helpers
srefs = ["1:0:19:283D:3FB:1:C00000:0:0:0:", "1:64:1:0:0:0:0:0:0:0:", "1:64:1:0:0:0:0:0:0:0", "1:320:2:0:0:0:0:0:0:0:", "1:7:1:0:0:0:0:0:0:0:FROM BOUQUET \"userbouquet.x.tv\" ORDER BY bouquet",
         "1:0:1:0:0:0:0:0:0:0:http%3a//x.tv/live.m3u8:Name", "4097:0:1:0:0:0:0:0:0:0:http%3a//a.b/c%20d:Chan", "4097:0:1:1:2:3:4:0:0:0:http%3a//a.b/c:N", "1:0:1:0:0:0:0:0:0:0:rtsp%3A//h/x",
         "5001:0:1:0:0:0:0:0:0:0:udp://1.2.3.4:1234:Name", "1:0:0:0:0:0:0:0:0:0:", "", "x", "1:abc:1", "1:512:1:0:0:0:0:0:0:0:", "1:0:1:0:0:0:0:0:0:0:http%3a//a/%E9", "1:0:1:0:0:0:0:0:0:0:plain", "8193:0:1:1:0:0:0:0:0:0:http://x", "1:0x40:1", "1: 64 :1", "1:-1:1", "1:1_0:2", "1:7"]
for s in srefs:
    for fn in ("ref_fields", "ref_flags", "is_marker", "is_bouquet", "iptv_address", "ref_key", "picon_name"):
        add(fn, s)
for t in ["45:12", "1:02:03", "?:??", "", " 5:00 ", "5", "1:2:3:4", "a:b", "-1:30", "1_0:00", "1.5:2", "٣:٤", None, "00:00:00"]:
    add("e2_length", t)
for t in ["12", "12.9", "x", "", None, "1e2", " 5 ", "-3"]:
    add("e2_int", t); add("tvh_num", t)
# enigma2 urls / rows
OPTS = [{}, {"stream_port": "8002"}, {"stream_port": 8003}, {"stream_port": "x"}, {"iptv_direct": False}, {"stream_login": "no"}, {"picons": "0"}, {"iptv_direct": "off", "stream_login": "yes", "picons": "TRUE"}]
SERVERS = ["vuduo2", "http://[::1]:8080", "box.lan:81", "https://h/tv"]
for sv in SERVERS:
    for o in OPTS:
        for (u, p) in (("", ""), ("me", "pw")):
            for s in srefs[:12]:
                add("e2_stream_url", sv, u, p, o, s)
                add("e2_icon", sv, u, p, o, True, s); add("e2_icon", sv, u, p, o, False, s)
# e2 channel rows (tree)
def items(depth):
    out = []
    for i in range(random.randint(0, 6)):
        r = random.random()
        if r < .25 and depth < 5:
            out.append(["1:7:1:0:0:0:0:0:0:0:FROM BOUQUET \"b%d\" ORDER BY bouquet" % random.randint(0, 99), random.choice(["Sub %d" % i, "", "  Sp  ace "])])
        elif r < .35: out.append(["1:64:1:0:0:0:0:0:0:0:", "---"])
        elif r < .4: out.append(["1:512:1:%x:0:0:0:0:0:0:" % i, "hidden"])
        elif r < .5: out.append(["", "empty"])
        elif r < .65: out.append(["4097:0:1:0:0:0:0:0:0:0:http%%3a//a.b/%d" % i, random.choice(["", "IPTV %d" % i])])
        else: out.append(["1:0:19:%X:3FB:1:C00000:0:0:0:" % random.randint(1, 50), random.choice(["Chan %d" % i, "", "Dup"])])
    return out
for _ in range(25):
    sub = {}
    def mk(d):
        it = items(d)
        for sref, _n in it:
            if "FROM BOUQUET" in sref and sref not in sub:
                sub[sref] = None
                sub[sref] = mk(d + 1) if random.random() < .9 else "raise"
        return it
    top = mk(1)
    add("e2_channel_rows", "vuduo2", "me", "pw", random.choice(OPTS), random.choice([True, False]), top, "Cat", sub)
# e2 recording
for _ in range(30):
    m = {}
    for k in ("e2filename", "e2servicereference", "e2title", "e2description", "e2descriptionextended", "e2servicename", "e2time", "e2length"):
        if random.random() < .8:
            m[k] = random.choice({
                "e2filename": ["/hdd/movie/20200101 - BBC - Show.ts", "/hdd/a b/ü.mkv", "", "rel/path.ts", "/x/noext", "/x.y/noext", "/a/b.c.d"],
                "e2servicereference": ["1:0:0:0:0:0:0:0:0:0:/hdd/movie/x.ts", "1:0:0:0:0:0:0:0:0:0:/a:b/c.ts", "nocolons", "1:0:1:2", ""],
                "e2title": ["Show", "", "T"], "e2description": ["d", "", "same"], "e2descriptionextended": ["e", "", "same", "d"],
                "e2servicename": ["BBC", ""], "e2time": ["1700000000", "x", "", "17e8"], "e2length": ["45:12", "?:??", "1:02:03"]}[k])
    add("e2_recording", "vuduo2", random.choice(["", "me"]), "p@w", {}, m)
# tvheadend
tvh_chs = []
for i in range(30):
    c = {}
    if random.random() < .95: c["uuid"] = random.choice(["u%d" % i, "u%d" % (i % 7), ""])
    if random.random() < .8: c["name"] = random.choice(["Ch %d" % i, "ch %d" % (30 - i), "", None, "ÄÖ", "Z"])
    if random.random() < .8: c["number"] = random.choice([i, 0, "5", None, 2.5, "x", i % 4])
    if random.random() < .7: c["enabled"] = random.choice([True, False, 0, 1, None])
    if random.random() < .7: c["icon"] = random.choice(["http://i/x.png", "imagecache/12", "", None])
    if random.random() < .7: c["icon_public_url"] = random.choice(["/imagecache/5", "http://p/x", "", None, "//x"])
    if random.random() < .8: c["tags"] = random.choice([["t1"], ["t2", "t1"], ["t3", "nope"], [], None, ["t1", "t1"], [5, "t2"]])
    tvh_chs.append(c)
tvh_tags = [{"uuid": "t1", "index": 2, "name": "Beta"}, {"uuid": "t2", "index": 2, "name": "alpha"}, {"uuid": "t3", "index": "0", "name": ""}, {"uuid": "t4", "enabled": False, "name": "off"},
            {"uuid": "t5", "internal": True, "name": "int"}, {"name": "nouuid"}, {"uuid": "t1", "index": 9, "name": "Again"}]
for o in [{}, {"profile": "pass"}, {"profile": " web tv "}]:
    for (u, p) in (("", ""), ("me", "pw")):
        add("tvh_rows", "box:9981", u, p, o, tvh_tags, tvh_chs)
        add("tvh_rows", "box:9981", u, p, o, [], tvh_chs)
tvh_recs = []
for i in range(25):
    r = {}
    for k, vals in {"uuid": ["r%d" % i, "", None], "url": ["dvrfile/r%d" % i, "/dvrfile/x", "", None, "///z"], "start_real": [1700000000, 0, "5", None], "start": [1700000500, 0, None], "stop_real": [1700003600, 0],
                    "stop": [1700004000, 0], "duration": [3600, 0, None, "90"], "disp_title": ["T", "", None, "None"], "disp_subtitle": ["Ep", "", None], "disp_description": ["Desc\n\n\n\nx", "", None],
                    "disp_summary": ["Sum", ""], "disp_extratext": ["Extra", ""], "filename": ["/rec/a.mkv", "/r.x/a", "a.ts", "", None, "/a/b.c.d"], "channelname": ["BBC", "", None, 5]}.items():
        if random.random() < .75: r[k] = random.choice(vals)
    tvh_recs.append(r)
for (u, p) in (("", ""), ("me", "pw")): add("tvh_recordings", "box:9981", u, p, tvh_recs)
# hdhomerun
for n in ["5.1", "5-1", "12", "", "x", "7.2.3", "-3", " 4 ", "1_0.2", "٣"]: add("hdhr_major", n)
lineup = []
for i in range(30):
    e = {}
    for k, vals in {"GuideNumber": ["%d.%d" % (i, i % 3), "", None, "x", 9], "GuideName": ["Chan %d" % i, "", None], "URL": ["http://t/auto/v%d" % i, "http://t/a?x=1", "", None],
                    "DRM": [1, "1", 0, "yes", "True", None, "no", True], "Favorite": [1, 0, "yes", None, True], "HD": [1, 0, "true", None], "ImageURL": ["http://i", "", None], "Logo": ["http://l", None]}.items():
        if random.random() < .8: e[k] = random.choice(vals)
    lineup.append(e)
lineup += ["junk", 5, None, []]
for o in [{}, {"transcode": " mobile "}, {"show_drm": "yes"}, {"hd_group": True}, {"hd_group": "1", "show_drm": True, "transcode": "heavy"}]:
    for (u, p) in (("", ""), ("me", "pw")):
        add("hdhr_rows", "tuner.local:80", u, p, o, lineup)
add("hdhr_rows", "t", "", "", {}, {"not": "list"})
add("hdhr_packet")
import zlib, struct
def reply(ptype, tags, crc_ok=True, trunc=None):
    payload = b"".join(bytes([t, len(v)]) + v for t, v in tags)
    body = struct.pack(">HH", ptype, len(payload)) + payload
    d = body + struct.pack("<I", zlib.crc32(body) & (0 if False else 0xFFFFFFFF) ^ (0 if crc_ok else 1))
    return d if trunc is None else d[:trunc]
for d in [reply(3, [(1, b"\x00\x00\x00\x01"), (2, b"\x10\x20\x30\x40"), (0x2A, b"http://192.168.1.9:80")]), reply(3, [(1, b"\x00\x00\x00\x05"), (2, b"\xab\xcd\xef\x01")]),
          reply(2, [(1, b"\x00\x00\x00\x01")]), reply(3, [(1, b"\x00\x00\x00\x01")], crc_ok=False), reply(3, []), reply(3, [(1, b"\x00\x00")]), b"", b"short",
          reply(3, [(2, b"\x00\x00\x00\x00"), (0x2A, b"  http://x  ")]), reply(3, [(0x2A, b"\xff\xfe\xfd")]),
          reply(3, [(1, b"\x00\x00\x00\x05"), (0x2A, bytes(range(65, 65 + 100)))])]:
    add("hdhr_reply", list(d), "10.0.0.7")
# 0x80+ length encoding
body = struct.pack(">HH", 3, 140) + bytes([0x2A, 0x80 | (130 & 0x7F), 130 >> 7]) + b"a" * 130
body += b"\x00" * (4 + 140 - len(body))
add("hdhr_reply", list(body + struct.pack("<I", zlib.crc32(body))), "10.0.0.8")
for u in ['http://[::1]/x', 'http://[fe80::1%eth0]/', 'http://[fe80::1%]/', 'http://[fe80::1%a%b]/', 'http://[fe80::1%a/b]/', 'http://[1.2.3.4]/', 'http://[abc]/', 'http://[]/', 'http://[v1.x]/', 'http://[v1.]/', 'http://[vZ.x]/', 'http://[v.x]/', 'http://[vF.a.b]/', 'http://[::ffff:1.2.3.4]:80/', 'http://[1:2:3:4:5:6:7:8]/', 'http://[1:2:3:4:5:6:7:8:9]/', 'http://[::g]/', 'http://u:p@[::1]:8080/c/', 'http://[::1]x/', 'http://[2001:db8::1]', 'http://[ ::1]/', 'http://[::1 ]/', 'http://[::1]]/', 'http://[[::1]/', '[::1]', '[::1]:99', '[1.2.3.4]:80', '[bad]:80']:
    for port in (80, 8001): add("normalize_server", u, port)
    add("with_login", u, "me", "pw")
json.dump(C, open("box_cases.json", "w"))
print(len(C))
