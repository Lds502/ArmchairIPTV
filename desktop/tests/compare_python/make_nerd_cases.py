import json, random, os
random.seed(21)
C = []
def add(fn, *a): C.append({"fn": fn, "args": list(a)})
# --- hls cap
for q in ["", None, "1080", "1080p", " 720P ", "480", "lowest", "LOWEST", "best", "360", "p", "1080pp", 1080, "٣"]:
    for k in [0, None, "", "800", 800, 800.9, "1e3", "x", "nan", -5, "  7 ", True, "2_0", "1_000"]:
        add("cap_of", q, k)
add("cap_of", "720", "inf")
caps = [{}, {"lowest": True}, {"height": 1080}, {"height": 720, "bits": 3000000}, {"bits": 2500000}, {"height": 480, "lowest": True}, {"height": 1080, "bits": 100}]
for c in caps:
    add("hls_options", c, True); add("hls_options", c, False); add("describe", c)
def vtrack(i, prog=None, sel=False):
    t = {"type": "video", "id": i + 1, "hls-bitrate": random.choice([500000, 1500000, 3000000, 6000000, 0, None, "4000000", "x"]),
         "demux-w": random.choice([640, 1280, 1920, 1920, 0, None, "854"]), "demux-h": random.choice([360, 720, 1080, 800, 1088, 0, None, "480"])}
    if prog is not None: t["program-id"] = prog
    if sel: t["selected"] = True
    if random.random() < .08: t["albumart"] = True
    if random.random() < .05: t["image"] = 1
    if random.random() < .05: t["id"] = None
    return t
def atrack(i, prog=None, sel=False):
    t = {"type": "audio", "id": 100 + i, "hls-bitrate": random.choice([64000, 128000, 192000, 0]), "lang": random.choice(["en", "de", None, ""]), "title": random.choice(["Main", "Alt", None])}
    if prog is not None: t["program-id"] = prog
    if sel: t["selected"] = True
    return t
for n in range(300):
    tr = []
    nv = random.choice([0, 1, 2, 3, 5, 6])
    sel = random.randrange(0, max(nv, 1))
    for i in range(nv): tr.append(vtrack(i, random.choice([None, i, i % 2, float(i)]), i == sel and random.random() < .7))
    na = random.choice([0, 0, 1, 2, 4, 6])
    asel = random.randrange(0, max(na, 1))
    for i in range(na): tr.append(atrack(i, random.choice([None, i % 3, i]), i == asel and random.random() < .7))
    if random.random() < .1: tr.append("junk")
    if random.random() < .1: tr.append({"type": "sub", "id": 9})
    random.shuffle(tr)
    add("pick", tr if random.random() < .95 else random.choice([None, []]), random.choice([c for c in caps if c.get("height")] + [{}, {"lowest": True}, {"bits": 1}]))
# --- channel numbers
for v in [5, "5", " 7 ", "0", 0, -1, 99999, 100000, "99999", True, False, None, 5.0, 5.5, "5.0", "x", "", "٣", "1_0", [], "+4", "-4"]: add("chno_valid", v)
def rnd_settings():
    d = {}
    return d
ops = []
sidpool = ["1", "2", "3", "abc", "x y", "é", "10"]
for pid_case in range(40):
    pid = random.choice(["p1", "p2", "pé", "p3"])
    seq = []
    pre = random.choice(["", "{}", '{"1": 5, "2": "7", "3": 0, "4": true, "abc": 99999, "": 3}', "not json", "[1,2]", '{"a": 100000}', '{"1": 5, "1": 6, "2": 5}', '{"x": 5.5, "y": "6"}'])
    seq.append(["raw", pid, pre])
    for _ in range(random.randint(1, 8)):
        r = random.random()
        if r < .45: seq.append(["set", pid, random.choice(sidpool + [1, 2, 3]), random.choice([1, 2, 5, 7, 0, None, "9", "x", 99999, 100000, True, "٣"])])
        elif r < .55: seq.append(["clear_all", pid])
        elif r < .75:
            rows = [{"stream_id": random.choice(sidpool + [1, 2, 3, None]), "num": random.choice([1, 2, 3, 4, None, "5"]), "name": "n"} for _ in range(random.randint(0, 8))]
            if rows and random.random() < .3: rows[0]["_header"] = True
            seq.append(["number_all", pid, rows, random.random() < .7])
        elif r < .9:
            rows = [{"stream_id": random.choice(sidpool + [1, 2, 3, None]), "num": random.choice([1, 2, 3, 4, None, "5", 7]), **({"_num_own": random.choice([9, 4, None])} if random.random() < .3 else {}), **({"_header": True} if random.random() < .1 else {})} for _ in range(random.randint(0, 8))]
            seq.append(["find", pid, rows, random.choice([1, 2, 3, 4, 5, 7, 9, "5", 0, None, True, 100000])])
        else:
            rows = [{"stream_id": random.choice(sidpool + [1, 2, 3, None]), "num": random.choice([1, 2, 3, 4, None, "5", 7]), **({"_num_own": random.choice([9, 4, None])} if random.random() < .3 else {})} for _ in range(random.randint(0, 8))]
            seq.append(["shown_apply", pid, rows])
    add("chno_seq", seq)
# --- mpv options / headers
mpv_texts = ["", None, "hwdec=auto\n# c\nvolume = 50\n", "--cache=yes\n--no-audio\nfoo_bar=1", "vo=gpu\nwid=5\nprofile=x\nkeep=1\n", "[default]\na=1\n[hq]\nb=2\n", "[Default]\nz=1", "a=\"q v\"\nb='s'\nc=\"x\nd=''", "x=1 # note\ny=2#no", "A=B\nC_D=E\n  spaced =  v  ",
             "=nokey\n1abc=1\n-_x=1\nok-1_2=3", "force_window=yes\nconfig_dir=x", "a=b=c\n\n\r\nz=\r\nq=1\rw=2", "key=\u00e9\n\u00c9=1", "--=1\n---x=1", "a=\"\"", "a=\"", "[]\nx=1", "x=1\u2028y=2\x0bz=3", "tab\t=\t5"]
for t in mpv_texts: add("parse_mpv_options", t)
hdr_texts = ["", None, "X-A: b\nY=z\n# c\n", "Name:\nOther: v", "Bad Name: v\n:x\nok:v", "  Spaced  :   v  v  ", "User-Agent: x\nuser-agent: y\nUser-Agent: z", "A:b:c\nB=c=d", "X!#$%&'*+.^_`|~-: v", "é: v", "A\u00a0:\u00a0v", "A: \u00a0", "Referer: http://x/\n"]
for t in hdr_texts: add("parse_headers", t)
ifc = ["", None, "lo0: flags=8049<UP,LOOPBACK,RUNNING,MULTICAST> mtu 16384\n\tinet 127.0.0.1 netmask 0xff000000\nutun3: flags=8051<UP,POINTOPOINT,RUNNING,MULTICAST> mtu 1380\n\tinet 10.2.0.2 --> 10.2.0.2 netmask 0xffffffff\nutun4: flags=8051<UP,POINTOPOINT> mtu 1380\n\tinet6 fe80::1 prefixlen 64\nwg0: flags=8010<POINTOPOINT> mtu 1\n\tinet 10.0.0.1 netmask 0xff\nppp0: flags=8051<UP,RUNNING> mtu 1\n  inet 1.2.3.4\ntun1: flags=1<UP,X> mtu\n\tinet x\ntap0: flags=8051<DOWN,UP2> mtu 1\n\tinet 9.9.9.9\nutun9: flags=ab<UP> \n\tinet 5.5.5.5\n",
       "ipsec0: flags=8051<UP,RUNNING>\n\tinet 192.168.1.1\nen0.1: flags=1<UP>\n\tinet 1.1.1.1\nutun0: flags=<UP>\n\tinet 1.1.1.1\nutun1: flags=8051 <UP>\n\tinet 1.1.1.1", "tun5: flags=7<UP,>\n inet 7.7.7.7", "tun5: flags=7<UP>\n  inet 7", "tun5: flags=7<UP>\n inetx 7.7.7.7", "tun5: flags=7<UP>\ninet 7.7.7.7", "tun5: flags=7<UP>\n\tinet \u0663"]
for t in ifc: add("parse_ifconfig", t)
ipc = ["", None, "Windows IP Configuration\n\nEthernet adapter WireGuard Tunnel:\n\n   IPv4 Address. . . : 10.0.0.2\n\nEthernet adapter Ethernet:\n   IPv4 Address. . . : 192.168.1.5\n\nUnknown adapter Local Area Connection:\n\n   Media State . . : disconnected\n\nEthernet adapter Mullvad:\n   IPv4 Address: 10.9.0.1\n   IPv4 x\n\nTailscale:\n   IPv4 Address . : 100.1.2.3\n\nwg3 stuff:\n   IPv4 Address 1.2.3.4\n\nEthernet adapter OpenVPN TAP-Windows6:\n   IPv4 Address. : 10.8.0.2\n  \n\nEthernet adapter :\n   IPv4 Address. : 1.1.1.1\n",
       "Ethernet adapter Proton: \nIPv4 1.2.3.4\nPPP adapter x adapter y:\n IPv4 5.5.5.5\nEthernet adapter wg5:\n   IPv4 Address: 7.7.7.7\nEthernet adapter awg5:\n   IPv4 Address: 7.7.7.7\nEthernet adapter ZeroTier One [x]:\n  IPv4 1.2.3.4\n", " indented adapter x:\n IPv4 Address 1.1.1.1", "x: \u00a0\nIPv4 1.2.3.4\n", "A adapter b:c:\nIPv4 1.2.3.4\nCisco AnyConnect:\nIPv4 1.2.3.4\nFortinet:\n1.2.3.4 IPv4"]
for t in ipc: add("parse_ipconfig", t)
# --- network helpers
hosts = ["", None, "localhost", "LOCALHOST", "fritz.box", "box.local", "my.lan", "vuduo2", "example.com", "x.home.arpa", "a.internal", "a.localdomain", "10.0.0.1", "192.168.1.1", "172.16.5.5", "172.32.0.1", "8.8.8.8", "127.0.0.1", "127.1", "169.254.1.1", "100.64.0.1", "0.0.0.0", "255.255.255.255", "192.0.0.9", "192.0.0.8", "192.0.2.1", "198.18.0.1", "203.0.113.5", "240.0.0.1",
         "::1", "[::1]", "fe80::1", "fe80::1%eth0", "fc00::1", "fd12:3456::1", "2001:db8::1", "2001:4860::8888", "2001::1", "2001:1::1", "2001:1::3", "2001:3::1", "::", "::ffff:192.168.1.1", "::ffff:8.8.8.8", "64:ff9b::1", "64:ff9b:1::1", "100::1", "2002::1", "::ffff:c0a8:101", "1:2:3:4:5:6:7:8", "1::2::3", "10.0.0", "10.0.0.256", "010.0.0.1", "10.0.0.1.", "10.0.0.1..", " 10.0.0.1 ", "[fe80::1]", "x.local.", "[[::1]]", "::1.2.3.4", "1:2:3:4:5:6:1.2.3.4", "1:2:3:4:5:6:7:1.2.3.4", ":1", "1:", "::1::", "1:::2", "g::1", "12345::1", "٣.٣.٣.٣", "a%b", "10.0.0.1%x", "fe80::1%"]
for h in hosts: add("is_home_host", h)
urls = ["", None, "file:///x.ts", "FILE:x", "/home/u/x.mkv", "C:\\x\\y.ts", "udp:@239.0.0.1:1234", "http://192.168.1.2/x", "http://example.com/x", "rtsp://vuduo2:554/x", "http://[::1]:80/", "http://[fe80::1]/", "http://u:p@box.lan:8080/s", "  /x  ", "x.ts", "HTTP://EXAMPLE.COM", "hls:foo", "dvb:x", "http://", "http://[::1/", "mms://10.0.0.1/", "srt://x", "ftp://localhost/", "rtmps://1.2.3.4/x", "xyz://a", "relative/path.ts", "://x", "http://LOCALHOST:8080", "http://127.0.0.1", "http://127.9.9.9/", "http://[::1]", "http://::1/", "https://x.local/"]
for u in urls:
    add("is_own_file", u); add("is_lan_url", u)
    for k in (None, "", "enigma2", "xtream", "hdhomerun"): add("is_local_stream", u, k)
    add("is_loopback", u)
add("is_loopback", "http://[::1/x")
# --- profile
SETS = []
def rs(**kw): SETS.append(kw)
rs()
rs(nerd_enabled="true")
rs(nerd_enabled="yes", nerd_user_agent="vlc", nerd_headers="X-A: 1\nX-B=2", nerd_referer="http://ref/", nerd_proxy="http://px:8080")
rs(nerd_enabled="1", nerd_user_agent=" custom UA ", nerd_proxy_player="false", nerd_proxy="socks5://p")
rs(nerd_enabled="on", nerd_user_agent="Chrome", nerd_mpv_options="vo=gpu\nhwdec=vaapi\nvolume=70", nerd_net_timeout="15", nerd_reconnect_max="30", nerd_spdif="ac3, dts ,pcm,truehd", nerd_shaders="~/a.glsl; /b.glsl\n  \n/c.glsl",
   nerd_video_sync="display-resample", nerd_interpolation="yes", nerd_demux_max_mb="200", nerd_probe="thorough", nerd_hls_quality="720p", nerd_hls_max_kbps="4000")
rs(nerd_enabled="true", nerd_probe="instant", nerd_hls_quality="lowest", nerd_net_timeout="x", nerd_reconnect_max="-4", nerd_demux_max_mb="1.9", nerd_interpolation="no")
rs(nerd_enabled="true", nerd_hls_quality="1080", nerd_hls_max_kbps="2500.5", nerd_video_sync="  ", nerd_spdif="", nerd_shaders=";;")
rs(nerd_enabled="true", nerd_mpv_config_dir="/tmp/nerdconf", nerd_mpv_options="x=1\nhwdec=no")
rs(nerd_enabled="true", nerd_mpv_config_dir="/tmp/nerdconf/", nerd_probe="other")
rs(nerd_enabled="true", nerd_mpv_config_dir="/tmp/nonexistent-dir-x")
rs(nerd_enabled="true", nerd_hls_max_kbps="inf")
rs(nerd_enabled="true", nerd_net_timeout="nan", nerd_reconnect_max="1e2")
rs(nerd_enabled="true", nerd_referer="R1", nerd_headers="Referer: H\nAccept: x")
srcs = [None, {}, {"user_agent": "kodi"}, {"user_agent": "mine", "_kind": "stalker"}, {"headers": "X-S: s\nX-A: over", "referer": " http://r/ "}, {"proxy": "direct"}, {"proxy": "OFF"}, {"proxy": "http://own:1"}, {"_kind": "enigma2"}, {"_kind": "tvheadend", "proxy": "http://own:2"},
        {"_kind": "xtream", "user_agent": "", "headers": None, "referer": ""}, {"user_agent": "mag", "udpxy": "router:4022/"}, {"udpxy": "http://u:1//"}]
for st in SETS:
    for src in srcs:
        add("profile", st, src, random.choice(["", "http://x/s", "http://127.0.0.1/s", "http://localhost:80/", "http://[::1]/x"]))
    add("core_options", st, True); add("core_options", st, False)
    add("vpn", st, False); add("vpn", st, True)
vpn_sets = [dict(nerd_enabled="true", nerd_vpn_guard="true"), dict(nerd_enabled="true", nerd_vpn_guard="true", nerd_vpn_lan="true"), dict(nerd_enabled="true", nerd_vpn_guard="true", nerd_vpn_iface="lo"), dict(nerd_enabled="true", nerd_vpn_guard="true", nerd_vpn_iface="nonexistent0"),
            dict(nerd_enabled="false", nerd_vpn_guard="true"), dict(nerd_enabled="true")]
for st in vpn_sets:
    for loc in (False, True): add("vpn", st, loc)
    for u in ["http://example.com/x", "http://192.168.1.2/x", "/home/x.mkv", "file:///x"]:
        for k in (None, "enigma2", "xtream"): add("blocks_stream", st, u, k)
for names in [["wg0", "tun0", "lo", "eth0"], [], ["lo"], ["WG0", "ZT1", "utun2"]]: add("vpn_interfaces", names)
# --- lists
names = ["", None, "BBC One HD", "Ünï & Co+ *HD", "Antena 3 HD", "HD", "hd", "TV 5 Monde", "Việt Nam TV", "Ελληνικά", "Ｆｕｌｌ１２", "ﬁlm ﬂow", "Œuvre Ø Æ ß ð þ ł đ", "№5 ™ ²³ ½", "𝐁𝐢𝐭", "İstanbul ı", "Çağrı", "ŉ ſ ĳ Ŀ", "日本語 ", "a_b-c.d", "  HD  ", "xhd", "Sport 1 HD+", "ǅ ǈ ǋ", "ㅤ", "ⅣⅤ ① ⑩"]
for n in names: add("snp_name", n)
keys = [None, "", "1:0:19:283D:3FB:1:C00000:0:0:0:", "4097:0:1:0:0:0:0:0:0:0:http%3a//x", "1:0:1", "x:0:1:0:0:0:0:0:0:0:", "1:0:19:283D:3FB:1:C00000:0:0:0", "٣:0:1:0:0:0:0:0:0:0:", "1:0:1:0:0:0:0:0:0:0:a:b:c", ":0:0:0:0:0:0:0:0:0:"]
for k in keys:
    for nm in ["BBC One HD", None, "HD", "Ünï"]:
        add("picon_names", {"_key": k, "name": nm})
add("picon_index", "/tmp/nerdpicons"); add("picon_index", "/tmp/nonexistent-picons"); add("picon_index", "")
def lrows(n=12):
    out = []
    for i in range(n):
        r = {"stream_id": random.choice([i, str(i), None, i]), "name": random.choice(["BBC One HD", "Ünï", "sky news", "ITV", "Channel 4 HD", "NoPicon", ""]),
             "stream_icon": random.choice(["", None, "http://old/x.png", "existing"]), "num": random.choice([1, 2, 3, 10, None, "7"]),
             "epg_channel_id": random.choice(["", None, "e1", "e2"])}
        if random.random() < .5: r["_key"] = random.choice(["1:0:19:283D:3FB:1:C00000:0:0:0:", "1:0:1:0:0:0:0:0:0:0:", "x"])
        if random.random() < .15: del r["stream_id"]
        out.append(r)
    return out
for st in [dict(nerd_enabled="true", nerd_picon_dir="/tmp/nerdpicons"), dict(nerd_enabled="true", nerd_picon_dir="/tmp/nerdpicons", nerd_picon_override="yes"), dict(nerd_enabled="true", nerd_epg_map_p1='{"1": "mapped1", "2": 5, "3": "", "x": null}'),
           dict(nerd_enabled="true", nerd_picon_dir="/tmp/nerdpicons", nerd_epg_map_p1='{"1": "mapped1", "3": "m3"}', nerd_picon_override="1", nerd_chno_p1='{"1": 50, "2": 51}'),
           dict(nerd_enabled="true", nerd_chno_p1='{"1": 50, "4": 51}'), dict(nerd_enabled="false", nerd_chno_p1='{"1": 50}', nerd_picon_dir="/tmp/nerdpicons"), dict(nerd_enabled="true", nerd_epg_map_p1="bad"), dict(nerd_enabled="true", nerd_epg_map_p1="[1]"), dict(nerd_enabled="true")]:
    for pid in ["p1", "", None, "p2"]:
        add("decorate", st, pid, lrows())
        add("decorate", st, pid, lrows())
for st in [dict(), dict(nerd_enabled="true"), dict(nerd_enabled="true", nerd_udpxy="router:4022/"), dict(nerd_enabled="true", nerd_udpxy="http://u:1")]:
    for url in ["udp://@239.1.1.1:1234", "rtp://239.1.1.1:5000", "UDP://@1.2.3.4:5", "http://x/y", "", "udp://", "udp://@", "rtp://@[ff02::1]:1234", "udp://@[ff02::1", "udp://1.2.3.4:5/x?y", "RTP://@a:1"]:
        for src in (None, {}, {"udpxy": " http://own:9/// "}, {"udpxy": "own"}):
            add("udpxy", st, url, src)
for pid, sid, eid in [("p1", 5, "e5"), ("p1", "5", ""), ("p1", 7, None), ("p2", "é", "x")]:
    add("set_epg_map", pid, [dict(), {"nerd_epg_map_p1": '{"5": "old", "6": "x"}'}, {"nerd_epg_map_p1": "bad"}, {"nerd_epg_map_p1": "[]"}, {"nerd_epg_map_p2": '{"é": "a"}'}], sid, eid)
for h in ['192.0.0.0', '192.0.0.7', '192.0.0.8', '192.0.0.9', '192.0.0.10', '192.0.0.11', '192.0.0.170', '192.0.0.171', '192.0.0.172', '192.0.0.255', '192.0.1.1', '192.0.2.255', '198.17.255.255', '198.18.0.0', '198.19.255.255', '198.20.0.0', '100.64.0.1', '172.15.255.255', '172.16.0.0', '172.31.255.255', '172.32.0.0', '169.254.0.0', '169.253.255.255', '223.255.255.255', '224.0.0.1', '239.255.255.255', '240.0.0.0', '255.255.255.254', '1.1.1.1', '::2', '::ffff:0:0', '::ffff:10.0.0.1', '::ffff:127.0.0.1', '2001::', '2001:1::2', '2001:2::1', '2001:20::1', '2001:2f::1', '2001:30::1', '2001:3f::1', '2001:4:112::1', '2001:4:113::1', '2001:1ff::1', '2001:200::1', '2003::1', 'fe7f::1', 'febf::1', 'fec0::1', 'fbff::1', 'fdff::1', 'fe00::1', '64:ff9b::808:808', '64:ff9b:1:ffff::1', '100:0:0:1::1', '100::ffff:ffff:ffff:ffff']:
    add("is_home_host", h)
for u in ['http://192.0.0.0/x', 'http://192.0.0.7/x', 'http://192.0.0.8/x', 'http://192.0.0.9/x', 'http://192.0.0.10/x', 'http://192.0.0.11/x', 'http://192.0.0.170/x', 'http://192.0.0.171/x', 'http://192.0.0.172/x', 'http://192.0.0.255/x', 'http://192.0.1.1/x', 'http://192.0.2.255/x'] + ["http://[::1]/x", "http://[abc]/x", "http://[1.2.3.4]/x", "http://[fe80::1%eth0]/", "http://[v1.x]/"]:
    add("is_lan_url", u); add("is_loopback", u)
json.dump(C, open("nerd_cases.json", "w")); print(len(C))
