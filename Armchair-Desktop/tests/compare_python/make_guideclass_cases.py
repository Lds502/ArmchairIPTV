"""Scenarios for the guide class: a provider that serves (or fails to serve) XMLTV, a clock, and the calls the app makes - loads, lookups,
restarts, damaged cache files, Settings > Guide - run through the real XmltvGuide (with Armchair's TrimmedGuide) and the C++ one."""
import base64, gzip, json, os, random
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "300"))
W0 = 1790000000
NAMES = ["SVT 1 HD", "SE: SVT 1", "BBC One", "ZDF", "Das Erste", "TF1 série", "ÅÄÖ 24", "Canal+ 1"]
TITLES = ["News", "Film: The End", "Café & Bar", "Série é", "Show", "Late Night", "Sport", "Morning", "kids", "", "Weather"]
DESCS = ["", "about the news", "Long text with Sport and film", "é", "Zeile1\nZeile2"]
def esc(s): return s.replace("&", "&amp;").replace("<", "&lt;")
def stamp(ts, fmt):
    import datetime
    return datetime.datetime.fromtimestamp(ts, datetime.timezone.utc).strftime(fmt)
def make_doc(now, nch, span_days, back_days):
    ids = ["ch%d.tv" % i for i in range(nch)]
    out = ['<?xml version="1.0" encoding="UTF-8"?>', "<tv>"]
    names = {}
    for i, c in enumerate(ids):
        nm = NAMES[i % len(NAMES)]; names[c] = nm
        out.append('<channel id="%s"><display-name>%s</display-name></channel>' % (c, esc(nm)))
    for c in ids:
        t = now - back_days * 86400 + R.randint(0, 7200)
        end = now + span_days * 86400
        while t < end:
            d = R.choice([900, 1800, 1800, 3600, 3600, 7200])
            fmt = R.choice(["%Y%m%d%H%M%S +0000", "%Y%m%d%H%M%S +0000", "%Y%m%d%H%M%S"])
            out.append('<programme start="%s" stop="%s" channel="%s"><title>%s</title><desc>%s</desc></programme>' % (
                stamp(t, fmt), stamp(t + d, fmt), c, esc(R.choice(TITLES)), esc(R.choice(DESCS))))
            t += d + R.choice([0, 0, 0, 300])
    out.append("</tv>")
    return "\n".join(out).encode(), ids, names
def spec(now, kind="ok"):
    r = R.random()
    if kind == "junk": body = R.choice([b"", b"not xml at all", b"<tv><programme", b"<html>hi</html>", b"\x1f\x8bjunk"])
    else:
        body, _, _ = make_doc(now, R.randint(1, 3), R.choice([0, 1, 2, 3]), R.choice([0, 1, 3, 9]))
        if R.random() < .35: body = gzip.compress(body)
    s = {"body": base64.b64encode(body).decode(), "status": 200, "cl": R.choice(["len", "len", "none", "small"]), "dt": R.choice([0.0, 0.1, 0.3, 0.7]), "plain_ok": True}
    if r < .08: s["status"] = R.choice([404, 500, 403])
    elif r < .14: s["fail"] = R.choice(["Timeout", "ConnectionError"])
    return s
def item(i, names):
    cid = R.choice(list(names))
    base = {"name": names[cid]}
    r = R.random()
    if r < .55: base["epg_channel_id"] = R.choice([cid, cid.upper(), " " + cid + " "])
    elif r < .7: base["epg_channel_id"] = "nope"
    elif r < .8: base["epg_channel_id"] = None
    if R.random() < .15: base["name"] = "SE: " + names[cid] + " HD"
    if R.random() < .05: base["name"] = None
    base["stream_id"] = i
    return base
cases = []
for n in range(N):
    kind = R.choice(["box", "m3u", "m3u", "xtream", "xtream", "custom", "multi", "nourl", "offline"])
    nch = R.randint(1, 4)
    body, ids, names = make_doc(W0, nch, 2, 1)
    urls = ["http://p%d.example/guide%d.xml" % (n % 5, k) for k in range(3)]
    c = {"kind": kind, "pid": R.choice(["p1", "p2", "default"]), "feeds": {}, "own": None, "epg_before": "", "epg_after": "", "custom": "", "extra": R.choice(["", "", "", "http://x.example/extra.xml", "http://x.example/a.xml http://x.example/b.xml,http://x.example/c.xml"]),
         "server": "http://srv.example:8080", "user": R.choice(["u", "us er", "ü&=/"]), "pw": R.choice(["p", "p w/ q", "pä"]),
         "keep": R.choice([7, 7, 7, 3, 1, 0]), "desc": R.choice([True, True, False]), "items": [item(i, names) for i in range(6)]}
    if kind == "box": c["own"] = R.choice([None, spec(W0)["body"], ""]) ; c["own_fail"] = R.random() < .1
    if kind == "m3u":
        c["epg_before"] = R.choice(["", "", urls[0]]); c["epg_after"] = R.choice(["", urls[0], urls[0] + " " + urls[1], urls[1] + ",http://dead.example/x.xml"])
        c["feeds"]["http://dead.example/x.xml"] = spec(W0, "junk")
    if kind == "custom": c["custom"] = R.choice([urls[2], " " + urls[2] + " "])
    if kind == "multi": c["custom"] = R.choice([urls[0] + " " + urls[1], urls[0] + "," + urls[1] + ";" + urls[2], urls[0] + "\n" + "http://dead.example/x.xml"])
    for u in urls: c["feeds"][u] = spec(W0, R.choice(["ok", "ok", "ok", "junk"]))
    if kind == "multi": c["feeds"]["http://dead.example/x.xml"] = spec(W0, "junk")
    c["feeds"][c["server"] + "/xmltv.php"] = spec(W0, R.choice(["ok", "ok", "junk"]))
    for u in ("http://x.example/extra.xml", "http://x.example/a.xml", "http://x.example/b.xml", "http://x.example/c.xml"): c["feeds"][u] = spec(W0)
    ops = []
    W = 0
    for _ in range(R.randint(4, 14)):
        r = R.random()
        if r < .17: ops.append({"op": "ensure", "force": R.random() < .25})
        elif r < .27:
            dt = R.choice([0, 60, 7200, 5 * 3600, 7 * 3600, 86400, 3 * 86400, 10 * 86400]); ops.append({"op": "advance", "dt": dt}); W += dt
        elif r < .36: ops.append({"op": "listings", "item": R.randrange(6), "limit": R.choice([1, 3, 8, 8])})
        elif r < .42: ops.append({"op": "now_for", "item": R.randrange(6)})
        elif r < .48: ops.append({"op": "current", "item": R.randrange(6)})
        elif r < .56: ops.append({"op": "programmes_in", "item": R.randrange(6), "lo": R.choice([-7200, -86400, 0, 3600]), "hi": R.choice([3600, 86400, 3 * 86400]), "keep": R.choice([None, None, "e", "Sport"])})
        elif r < .61: ops.append({"op": "past", "item": R.randrange(6), "days": R.choice([0, 1, 3, 9])})
        elif r < .67: ops.append({"op": "search", "items": [R.randrange(6) for _ in range(R.randint(1, 4))], "q": R.choice(["news", " SPORT ", "e", "", "zzz", "é"]), "lo": R.choice([-86400, 0]), "hi": R.choice([86400, 3 * 86400, 10 * 86400]), "limit": R.choice([2, 300])})
        elif r < .72: ops.append({"op": R.choice(["runs_out", "stale"]), "at": R.choice([None, None, 0, 3600 * 5])})
        elif r < .76: ops.append({"op": "restart"})
        elif r < .79: ops.append({"op": "clear"})
        elif r < .83: ops.append({"op": "settings", "keep": R.choice([7, 3, 1, 0]), "desc": R.choice([True, False]), "extra": R.choice(["", "http://x.example/extra.xml", "http://x.example/a.xml http://x.example/b.xml"])})
        elif r < .87: ops.append({"op": "index", "do": R.choice(["delete", "corrupt", "truncate", "old"])})
        elif r < .91: ops.append({"op": "cache", "do": R.choice(["delete", "corrupt", "plain", "empty", "newer"])})
        elif r < .94: ops.append({"op": "feed", "url": R.choice(list(c["feeds"])), "spec": spec(W0 + W, R.choice(["ok", "ok", "junk"]))})
        elif r < .96: ops.append({"op": "prune", "keep": R.choice([[], ["p1"], [c["pid"]]])})
        elif r < .98: ops.append({"op": "url"})
        else: ops.append({"op": "epg", "url": R.choice(["", urls[0], urls[1] + " " + urls[2]])})
    c["ops"] = ops
    cases.append(c)
json.dump(cases, open("guideclass_cases.json", "w"))
print(len(cases), "scenarios")
