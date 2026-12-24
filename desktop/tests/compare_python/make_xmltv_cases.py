"""XMLTV documents for parse_xmltv: well formed guides in every shape the providers send, and the same torn, mangled and mis-declared."""
import base64, gzip, json, os, random, zlib
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "1500"))
NAMES = ["SVT 1 HD", "SE: SVT 1", "bbc one", "BBC One HD", "ZDF", "Das Erste", "日本 TV", "Canal+ 1", "x", "", "  ", "TF1 série", "A&amp;E", "ÅÄÖ 24"]
TITLES = ["News", "news", " News ", "Film: The End", "Café &amp; Bar", "Série &#233;", "<![CDATA[Raw <b>]]>", "", "None", "日本 ニュース", "A\r\nB", "Show", "\tpad\t", "x" * 40]
DESCS = ["", "about", "Long text &lt;with&gt; entities", "<![CDATA[cdata desc]]>", " spaced ", "é", "Zeile1\nZeile2"]
FMT = ["%Y%m%d%H%M%S +0100", "%Y%m%d%H%M%S +0000", "%Y%m%d%H%M%S-0500", "%Y%m%d%H%M%S", "%Y%m%d%H%M%S Z", "%Y%m%d%H%M%S UTC", "%Y%m%d%H%M%S gmt", "%Y%m%d%H%M%S +01:00", "%Y%m%d%H%M%S +010000",
       "%Y%m%d%H%M%S  +0200 ", "%Y%m%d%H%M%S +2500", "%Y%m%d%H%M%S +0160", "%Y%m%d%H%M%S +01", "%Y%m%d%H%M%S +0100.5", "%Y%m%d%H%M%S +010030.25", "%Y%m%d%H%M%Sz"]
def fmt_time(ts, f):
    import datetime
    d = datetime.datetime.fromtimestamp(ts, datetime.timezone.utc)
    return d.strftime(f)
ODD = ["", "x", "2026", "202609272000", "20260931120000", "20260230120000", "20260101126000", "20260101120060", "00000101000000", "99991231235959", "20260101240000", "2026-09-27 20:00", "20260927200000 +0100 x",
       "20260329010500", "20260329013000", "20261025010500", "20261025013000", "20250330013000", "20251026013000", "20260329 10500", "2026032901050", "20260329010500+0100", "20260101 00000"]
def doc(now):
    chans = ["ch%d.tv" % i for i in range(R.randint(0, 5))] + R.choice([[], ["SVT1.se", "BBC.One", " Spacey ", "CAPS.Id"]])
    out = []
    for c in chans:
        names = "".join("<display-name%s>%s</display-name>" % (R.choice(["", "", ' lang="en"']), R.choice(NAMES)) for _ in range(R.choice([0, 1, 1, 2, 3])))
        if R.random() < .1: names += "<icon src='a.png'/>"
        out.append('<channel id="%s">%s</channel>' % (c if R.random() < .9 else c.upper(), names))
    for _ in range(R.randint(0, 40)):
        ch = R.choice(chans + ["", "unknown", "CH0.TV"]) if chans else R.choice(["x", ""])
        st = now + R.choice([-12, -8, -7, -3, -1, 0, 1, 2, 5]) * 86400 + R.randint(-80000, 80000)
        if R.random() < .3: st = now - R.randint(0, 3600) + R.choice([0, 1800, 3600])
        du = R.choice([1800, 3600, 7200, 600, 86400, 0, -300])
        f = R.choice(FMT)
        s, e = fmt_time(st, f), fmt_time(st + du, f)
        if R.random() < .06: s = R.choice(ODD)
        if R.random() < .06: e = R.choice(ODD)
        attrs = ['start="%s"' % s, 'stop="%s"' % e, 'channel="%s"' % ch]
        R.shuffle(attrs)
        if R.random() < .03: attrs = attrs[:2]
        body = ""
        for _ in range(R.choice([0, 1, 1, 1, 2])): body += "<title%s>%s</title>" % (R.choice(["", "", ' lang="sv"']), R.choice(TITLES))
        for _ in range(R.choice([0, 1, 1, 2])): body += "<desc>%s</desc>" % R.choice(DESCS)
        if R.random() < .1: body += "<category>x</category>"
        if R.random() < .05: body = body.replace("</title>", "<b/>tail</title>", 1)
        if R.random() < .03: body = "<!-- c -->" + body
        out.append("<programme %s>%s</programme>" % (" ".join(attrs), body) if R.random() < .97 else "<programme %s/>" % " ".join(attrs))
        if R.random() < .12: out.append(out[-1])
    head = R.choice(['<?xml version="1.0" encoding="UTF-8"?>\n', '<?xml version="1.0" encoding="utf-8"?>', '<?xml version="1.0"?>', "", '<?xml version="1.0" encoding="ISO-8859-1"?>', '<?xml version="1.0" encoding="windows-1252"?>',
                     '<?xml version="1.0" encoding="bogus"?>', "\ufeff", "\ufeff<?xml version=\"1.0\" encoding=\"UTF-8\"?>", '<!DOCTYPE tv SYSTEM "xmltv.dtd">', '<?xml version="1.0"?><!DOCTYPE tv SYSTEM "xmltv.dtd">\n', "<!-- c -->",
                     '<!DOCTYPE tv [<!ENTITY e "v">]>', "  \n"] if R.random() < .5 else [""])
    root = R.choice(["tv", "tv", "tv", 'tv generator-info-name="x"', 'tv xmlns="urn:x"', 'tv xmlns:a="urn:a"', "xmltv"])
    name = root.split()[0]
    tail = R.choice(["", "", "\n", "<!-- end -->", "junk", "<tv/>", "<?pi x?>"])
    return head + "<%s>\n%s\n</%s>" % (root, "\n".join(out), name) + tail
def mutate(s):
    for _ in range(R.choice([0] * 12 + [1, 2])):
        if not s: break
        k = R.random(); i = R.randrange(len(s))
        if k < .25: s = s[:i]
        elif k < .45: s = s[:i] + R.choice(["<", ">", "&", "\x00", "\x1b", "\ufffe", "</", "]]>", "--", '"', "&bogus;", "&#0;"]) + s[i:]
        elif k < .6: s = s[:i] + s[i + 1:]
        elif k < .8: s = s.replace("</programme>", "</progr>", 1)
        else: s = s[:i] + s[i:].replace(">", "", 1)
    return s
cases = []
for _ in range(N):
    now = R.choice([1700000000, 1774000000, 1790000000, 1769000000]) + R.randint(0, 200000)
    s = mutate(doc(now))
    enc = R.choice(["utf-8"] * 6 + ["latin-1", "cp1252"])
    try: b = s.encode(enc)
    except UnicodeEncodeError: b = s.encode("utf-8")
    if R.random() < .03: b += bytes([R.randrange(128, 256)])
    w = R.random()
    if w < .12: b = gzip.compress(b)
    elif w < .16: b = gzip.compress(b[:len(b) // 2]) + gzip.compress(b[len(b) // 2:])
    elif w < .19: b = gzip.compress(b)[:-5]
    elif w < .21: b = gzip.compress(b) + b"\0\0\0"
    elif w < .22: b = b"\x1f\x8b" + b
    cases.append({"b": base64.b64encode(b).decode(), "now": float(now), "keep": R.choice([0, 1, 7, 7, 7, 30]), "full": R.random() < .2})
json.dump(cases, open("xmltv_cases.json", "w"))
print(len(cases), "scenarios")
