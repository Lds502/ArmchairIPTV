"""Scenarios for the box clients (Tvheadend, Enigma2, HDHomeRun) against a scripted box: login, probes, catalogues, recordings, guides."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "5")))
N = int(os.environ.get("CASES", "600"))
NAMES = ["Das Erste", "ZDF HD", "\x86News\x87 24", "Café ΑΣ", "日本 TV", "Radio 1", "None", "Sky & Co <1>", "  spaced   name ", "x"]
def esc(t): return t.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
def X(tag, text): return "<%s>%s</%s>" % (tag, esc(str(text)), tag)
def decl(): return R.choice(['<?xml version="1.0" encoding="UTF-8"?>', '<?xml version="1.0"?>', '', '<?xml version="1.0" encoding="iso-8859-1"?>', '\ufeff<?xml version="1.0" encoding="utf-8"?>', '<!DOCTYPE e [<!ENTITY a "b">]>'])
def sref(i, kind=1):
    return "1:0:%d:%X:3FB:1:C00000:0:0:0:" % (kind, 0x280 + i)
def bref(n): return '1:7:1:0:0:0:0:0:0:0:FROM BOUQUET "userbouquet.b%d.tv" ORDER BY bouquet' % n
def maybe_bad(body):
    r = R.random()
    if r < .04: return body[: len(body) // 2]
    if r < .06: return "<html><body>login</body></html>"
    if r < .07: return ""
    if r < .08: return body.replace("</e2", "</xx", 1)
    if r < .10: return body + "<extra/>"
    if r < .11: return body.replace("<e2", "<e2:", 1)
    return body
def svc(sr, name): return "<e2service>%s%s</e2service>" % (X("e2servicereference", sr), X("e2servicename", name))
def e2_case():
    nb = R.randint(0, 3); routes = {}
    ow = R.random() < .6
    about = "<e2abouts><e2about>%s%s%s%s%s<e2nims><e2nim>%s</e2nim></e2nims></e2about></e2abouts>" % (
        X("e2webifversion", "OWIF 1.4" if ow else "1.3"), X("e2model", R.choice(["vuduo", "None", "Zgemma\x86"])), X("e2distroversion", "openatv 7"),
        X("e2imageversion", "2020"), X("e2enigmaversion", "2020"), X("name", "Tuner A"))
    routes["/web/about"] = [{"body": decl() + (maybe_bad(about) if R.random() < .25 else about)}]
    allsvc = "<e2servicelistrecursive>"
    tvlist = "<e2servicelist>"; per = {}
    idx = 0
    for b in range(nb):
        items = []
        for _ in range(R.randint(0, 5)):
            idx += 1
            r = R.random()
            if r < .08: items.append(("1:64:0:0:0:0:0:0:0:0:", "-- marker --"))
            elif r < .13: items.append(("1:0:1:%X:1:1:C00000:0:0:512:" % idx, "hidden"))
            elif r < .2: items.append(("4097:0:1:0:0:0:0:0:0:0:http%3a//ip.tv/s" + str(idx) + ".ts", "IPTV " + str(idx)))
            elif r < .27: items.append((bref(50 + idx), R.choice(NAMES)))      # a sub-bouquet
            else: items.append((sref(idx), R.choice(NAMES)))
        br = bref(b); name = R.choice(NAMES)
        per[br] = items
        tvlist += svc(br, name)
        allsvc += "<e2bouquet>%s%s%s</e2bouquet>" % (X("e2servicereference", br), X("e2servicename", name), "".join(svc(*it) for it in items))
        for it in items:
            if it[0].startswith("1:7") and it[0] not in per:
                sub = [(sref(900 + idx + k), R.choice(NAMES)) for k in range(R.randint(0, 3))]
                if R.random() < .2: sub.append((bref(60 + idx), "deeper"))
                per[it[0]] = sub
    tvlist += "</e2servicelist>"; allsvc += "</e2servicelistrecursive>"
    routes["/web/getservices|" + '1:7:1:0:0:0:0:0:0:0:FROM BOUQUET "bouquets.tv" ORDER BY bouquet'] = [{"body": decl() + maybe_bad(tvlist)}]
    routes["/web/getservices|" + '1:7:2:0:0:0:0:0:0:0:FROM BOUQUET "bouquets.radio" ORDER BY bouquet'] = [{"body": decl() + R.choice([tvlist, "<e2servicelist></e2servicelist>", "<e2servicelist>" + svc(bref(70), "Radio B") + "</e2servicelist>"])}]
    if R.random() < .7: per[bref(70)] = [(sref(500 + k, 2), "Radio " + str(k)) for k in range(R.randint(0, 3))]
    for k, items in per.items():
        routes["/web/getservices|" + k] = [R.choice([{"body": "<e2servicelist>" + "".join(svc(*it) for it in items) + "</e2servicelist>"}, {"body": "<e2servicelist>" + "".join(svc(*it) for it in items) + "</e2servicelist>"}, {"status": 500, "body": ""}, {"fail": "ConnectionError"}])]
    routes["/web/getallservices"] = [R.choice([{"body": allsvc}, {"status": 404, "body": ""}, {"body": "<other/>"}, {"body": allsvc}])]
    routes["/web/getallservices|radio"] = [R.choice([{"body": allsvc}, {"status": 404, "body": ""}])]
    movies = "<e2movielist>"
    for k in range(R.randint(0, 3)):
        movies += "<e2movie>%s%s%s%s%s%s%s</e2movie>" % (X("e2servicereference", "1:0:0:0:0:0:0:0:0:0:/hdd/movie/m%d.ts" % k), X("e2title", R.choice(NAMES)), X("e2description", "short\nline"),
                  X("e2descriptionextended", R.choice(["long text", "short\nline", ""])), X("e2servicename", "ZDF"), X("e2time", R.choice([1700000000, "x", "1.5e9"])), X("e2length", R.choice(["45:12", "1:02:03", "?:??"])))
        if R.random() < .3: movies += "<e2movie>%s</e2movie>" % X("e2filename", "/media/x y%d.mkv" % k)
    movies += "</e2movielist>"
    routes["/web/movielist"] = [R.choice([{"body": movies}, {"status": 404, "body": ""}, {"body": maybe_bad(movies)}])]
    ev = lambda sr, t, s, d: "<e2event>%s%s%s%s%s%s</e2event>" % (X("e2eventservicereference", sr), X("e2eventtitle", t), X("e2eventstart", s), X("e2eventduration", d), X("e2eventdescription", "sd"), R.choice([X("e2eventdescriptionextended", "ld"), "", X("e2eventdescriptionextended", "sd")]) + R.choice(["", X("e2eventgenre", "News")]))
    for k in per:
        if k.startswith("1:7"):
            es = "<e2eventlist>" + "".join(ev(sref(i), "Show%d" % i, 1700000000 + i * 3600, R.choice([3600, 0, 1800])) for i in R.sample(range(1, max(2, idx + 1)), min(3, max(1, idx)))) + "</e2eventlist>"
            routes["/web/epgmulti|" + k] = [R.choice([{"body": es}, {"body": es}, {"fail": "Timeout"}])]
    for i in range(1, idx + 3):
        routes["/web/epgservice|" + sref(i)] = [R.choice([{"body": "<e2eventlist>" + ev(sref(i), "T%d" % i, 1700000000, 3600) + "</e2eventlist>"}, {"fail": "ConnectionError"}])]
    routes["/web/zap"] = [{"body": X("e2simplexmlresult", "") .replace("<e2simplexmlresult></e2simplexmlresult>", "<e2simplexmlresult><e2state>True</e2state></e2simplexmlresult>")}]
    routes["/web/powerstate"] = [{"body": "<e2powerstate><e2instandby>false</e2instandby></e2powerstate>"}]
    routes["/web/timeradd"] = [{"body": "<e2simplexmlresult><e2state>true</e2state><e2statetext>ok</e2statetext></e2simplexmlresult>"}]
    return routes
def tvh_case():
    routes = {}
    routes["/api/serverinfo"] = [R.choice([{"json": {"sw_version": "4.2", "name": R.choice(["TVH", None]), "api_version": 19, "capabilities": R.choice([["a", "b"], ["a"], ["a", "b"], "xy", None, {"k": 1}, 5])}}] * 8 + [{"json": {"x": 1}}, {"json": []}, {"body": "<html>"}])]
    tags = [{"uuid": "t%d" % i, "name": R.choice(NAMES), "index": R.choice([i, 0, "x"]), "enabled": R.choice([True, True, False]), "internal": R.choice([False, False, True])} for i in range(R.randint(0, 3))]
    chans = [{"uuid": "c%d" % i, "name": R.choice(NAMES), "number": R.choice([i, 0, "5", None]), "enabled": R.choice([True, True, False]), "icon": R.choice(["", "http://i/x.png", None]),
              "icon_public_url": R.choice(["", "imagecache/1", "/imagecache/2"]), "tags": R.choice([[], ["t0"], ["t0", "t1", "zz"], None])} for i in range(R.randint(0, 5))]
    routes["/api/channeltag/grid"] = [R.choice([{"json": {"entries": tags}}, {"json": {"entries": tags}}, {"status": 500, "body": ""}, {"fail": "Timeout"}, {"json": {"entries": "x"}}])]
    routes["/api/channel/grid"] = [R.choice([{"json": {"entries": chans}}, {"json": {"entries": chans}}, {"json": {"entries": []}}, {"status": 404, "body": ""}, {"json": [1]}])]
    recs = [{"uuid": "r%d" % i, "disp_title": R.choice(NAMES), "disp_subtitle": R.choice(["", "ep"]), "filename": R.choice(["/rec/a.mkv", "/rec/b", ""]), "start_real": R.choice([1700000000, 0]), "stop_real": 1700003600,
             "duration": R.choice([0, 3600]), "url": R.choice(["", "dvrfile/x", "/dvrfile/y"]), "channelname": "ZDF"} for i in range(R.randint(0, 3))]
    routes["/api/dvr/entry/grid_finished"] = [R.choice([{"json": {"entries": recs}}, {"fail": "ConnectionError"}])]
    routes["/xmltv/channels"] = [R.choice([{"body": '<?xml version="1.0"?><tv><channel id="c0"/></tv>'}, {"body": "<html/>"}, {"status": 500, "body": ""}])]
    routes["/api/dvr/entry/create"] = [R.choice([{"json": {"uuid": "new1"}}, {"json": {}}, {"body": "no"}, {"json": [1]}])]
    return routes
def hdhr_case():
    routes = {}
    routes["/discover.json"] = [R.choice([{"json": {"DeviceID": "ABC", "FriendlyName": R.choice(["HD Prime", "", None]), "ModelNumber": "HDHR5", "TunerCount": R.choice([2, "3", None, "x", 2.5]), "LineupURL": R.choice(["http://dev/lineup.json?show=all", "", "http://10.1.1.1:5004/lineup.json"]), "DeviceAuth": R.choice(["auth1", ""]), "FirmwareVersion": "1"}},
                                         {"json": {"x": 1}}, {"json": []}, {"json": {"LineupURL": "/lineup.json"}}] + [{"json": {"DeviceID": "ABC", "FriendlyName": "HD", "TunerCount": 2, "LineupURL": "http://dev/lineup.json", "DeviceAuth": "a"}}] * 6)]
    lineup = [{"GuideNumber": R.choice(["1.1", "2", "7.3", ""]), "GuideName": R.choice(NAMES), "URL": R.choice(["http://dev:5004/auto/v1.1", "http://dev/x?y=1", ""]), "HD": R.choice([1, 0, "yes"]), "Favorite": R.choice([0, 1, "true"]), "DRM": R.choice([0, 0, 1]), "ImageURL": R.choice(["", "http://i/1.png"])} for _ in range(R.randint(0, 5))]
    routes["/lineup.json"] = [R.choice([{"json": lineup}, {"json": lineup}, {"json": {"x": 1}}, {"status": 500, "body": ""}])]
    routes["/lineup.json?show=all"] = routes["/lineup.json"]
    def guide(start):
        return [{"GuideNumber": "1.1", "Guide": [{"StartTime": 1700000000 + start + i * 100, "EndTime": 1700000000 + start + i * 100 + 90, "Title": R.choice(NAMES), "Synopsis": "syn", "Filter": R.choice([["News", "Sport"], [], "x", None, [1]]), "EpisodeTitle": "e"} for i in range(R.randint(0, 3))]},
                {"GuideNumber": "2", "Guide": R.choice([[], None, "x"])}]
    routes["https://api.hdhomerun.com/api/guide.php"] = [R.choice([{"json": guide(k * 1000)}, {"json": guide(k * 1000)}, {"fail": "Timeout"}, {"json": {"x": 1}}, {"status": 500, "body": ""}]) for k in range(3)]
    return routes
cases = []
for _ in range(N):
    kind = R.choice(["tvheadend", "enigma2", "hdhomerun"])
    routes = {"tvheadend": tvh_case, "enigma2": e2_case, "hdhomerun": hdhr_case}[kind]()
    user = R.choice(["", "bob", "bob", "bob", "bob", " bob "]); pw = R.choice(["pw", "", "p w&"])
    need = R.choice([None, None, None, "basic", "digest", "digest"])
    opts = {}
    for k, vals in [("recordings", [True, False, "no", "1", ""]), ("radio", [True, False, "off"]), ("stream_port", [8001, "17999", "x", ""]), ("iptv_direct", [True, False]), ("picons", [True, False]), ("profile", ["pass", "", "mat roska"]),
                    ("transcode", ["heavy", ""]), ("show_drm", [True, "yes"]), ("hd_group", [True, "yes"]), ("cloud_guide", [True, False, "no"]), ("stream_login", [True, False])]:
        if R.random() < .3: opts[k] = R.choice(vals)
    ops = [["authenticate"]] if R.random() < .6 else []
    for _ in range(R.randint(2, 12)):
        r = R.random()
        if r < .12: ops.append(["authenticate"])
        elif r < .26: ops.append(["live_categories"])
        elif r < .42: ops.append([R.choice(["live_streams", "live_streams"]), R.choice([None, "Everything", "box_all_channels", "box_channels", "ZDF HD", "x"])])
        elif r < .50: ops.append(["vod_categories"])
        elif r < .56: ops.append(["vod_streams", R.choice([None, "box-recordings", "x"])])
        elif r < .62: ops.append([R.choice(["vod_info_n", "vod_info_n", "vod_info"]), R.choice([0, 1, 2, "x", None, 12345])])
        elif r < .70: ops.append([R.choice(["live_url_n", "live_url_n", "live_url"]), R.choice([0, 1, 2, 5, "x", None])])
        elif r < .74: ops.append([R.choice(["vod_url_n", "vod_url"]), R.choice([0, 1, "x"])])
        elif r < .84: ops.append(["xmltv"])
        elif r < .87: ops.append(["clear_list_cache"])
        elif r < .91: ops.append(["advance_mono", R.choice([10, 100])])
        elif r < .94: ops.append(["account_info"])
        elif r < .96: ops.append(["link_ready"])
        else:
            avail = {"enigma2": ["add_timer_n", "zap_n", "power"], "tvheadend": ["add_timer_n"], "hdhomerun": ["link_ready"]}[kind]
            ops.append([R.choice(avail), R.choice([0, 1, 4])])
    ids = [("live_url_id",)]
    server = {"tvheadend": "box.lan", "enigma2": "box.lan", "hdhomerun": R.choice(["box.lan", "http://dev:80", ""])}[kind]
    if R.random() < .05: server = ""
    cases.append({"kind": kind, "server": server, "user": user, "pw": pw, "need": need, "options": opts, "routes": routes, "ops": ops, "mono0": 1000.0})
json.dump(cases, open("boxnet_cases.json", "w"), ensure_ascii=False)
print(len(cases), "scenarios")
