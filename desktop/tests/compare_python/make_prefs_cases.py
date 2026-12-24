"""Calls of prefs.py's functions with many inputs (the Settings rows, what the choices mean for mpv, the lines Settings shows, name tidying)."""
import json, os, random, sys
sys.path.insert(0, "__BACKEND__")
import prefs as P
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "3000"))
cases = []
pages = [s[0] for s in P.SECTIONS + P.SUBSECTIONS] + ["vod", "nope", ""]
ids = [s["id"] for s in P.SETTINGS]
def values_for(k):
    s = P.BY_ID[k]; ch = P.OWN_CHOICES.get(k, s["choices"])
    return [c[0] for c in ch] or [s["default"]]
MPV_KEYS = ["alang", "slang", "slang2", "subs", "subsize", "subpos", "subcolour", "subbox", "aspect", "deinterlace", "tonemap", "passthrough", "netbuf", "reconnect", "rewind", "rewinddisk"]
def rand_values():
    v = {}
    for k in MPV_KEYS:
        r = R.random()
        if r < .25: continue
        v[k] = R.choice(values_for(k)) if r < .93 else R.choice([True, False, 5, "junk"] if k not in ("subsize", "netbuf", "rewind") else [True, 7])
    return v
NAMES = ["UK: BBC One HD", "|US| CNN", "NF - Stranger Things", "BBC One [HD]", "Sky Sports | HD", "HD", "UK:", "FHD Eurosport 1 FHD", "US: ESPN (HD)", "AMZ The Boys", "EN - The Crown", "DSNP Andor",
         "Canal+ \u00bb Cin\u00e9ma", "\u00bb Arte", "Ré: Canal+ HD", "NF-Dark", "nf - dark", "Sport 1 | FHD |", "(UK) ITV", "[UK] ITV2", "UK | ITV3 | HD", "xx: yy: zz", "", " ", "HD HD", "AMZ", "NF -", "Film4 HD \u2013", "\u2013 Film4", "UK:BBC", "HDTV", "tvHD"]
ENTRIES = ["UK:", "|US|", "NF -", "HD", "FHD", "AMZ", "EN -", "DSNP", "\u00bb", "(UK)", "[UK]", "UK |", "re:^\\w{2}:", "re:\\bHD\\b", "re:[", "re:(?i)hd", "NF", "US:", "|", "-", "\u2013", "Ré:", "re:^\\W+"]
for _ in range(N):
    k = R.random()
    if k < .08: cases.append(["rows_for", R.choice(pages)])
    elif k < .12: cases.append(["page_info", R.choice(pages)])
    elif k < .22:
        sid = R.choice(ids); ch = [c[0] for c in P.OWN_CHOICES.get(sid, P.BY_ID[sid]["choices"])]
        cases.append(["step", sid, R.choice(ch + ["zzz", ""]) if ch else "x", R.choice([1, -1, 1, -1, 2, 5])])
    elif k < .27:
        sid = R.choice(ids); ch = [c[0] for c in P.OWN_CHOICES.get(sid, P.BY_ID[sid]["choices"])]
        cases.append(["label_of", sid, R.choice(ch + ["zzz"]) if ch else "x"])
    elif k < .31: cases.append(["audio_filter", R.choice(["off", "gentle", "strong", "loudness", "x"]), R.choice([0, 0.0, 3, 6, 9.5, -3, 0.1, 12]), R.choice([0, 2, 6, 8])])
    elif k < .36:
        v = rand_values()
        if R.random() < .3: v["centre"] = R.choice(["0", "3", "6", "x", "9.5", 3, 6.5])
        if R.random() < .3: v["normalise"] = R.choice(["off", "gentle", "strong", "loudness"])
        cases.append(["audio_settings", v])
    elif k < .55: cases.append(["mpv_options", rand_values()])
    elif k < .58:
        res = {}
        for key in ("live", "movies", "shows"):
            if R.random() < .7: res[key] = {"all": R.choice([0, 5, 1234, 1234567]), "only_in_categories": R.choice([0, 0, 3, 12345])}
        cases.append(["describe_library", R.choice([res, {}, None])])
    elif k < .62:
        ui = {}
        for key, vals in (("status", ["Active", "Expired", "", None]), ("exp_date", ["1790000000", "1700000000", "0", "", None, "soon", "999999999999", 1790000000]), ("max_connections", ["1", "", None, 3, "5"]), ("active_cons", ["0", "2", None, 1])):
            if R.random() < .8: ui[key] = R.choice(vals)
        cases.append(["describe_account", R.choice([{"user_info": ui}, {"user_info": {}}, {}, None]), 1789000000.5])
    elif k < .65: cases.append(["rec_folders", R.choice(["/home/u", "/home/u/", "", "/"]), R.choice(["", "/mnt/x", "/home/u/Videos", "/home/u/Music"]), R.choice([[], ["/mnt/a", "/media/b/"], ["/home/u/Videos"]])])
    elif k < .68: cases.append(["tidy_path", R.choice(["/home/u", "/home/u/Videos", "/home/user/x", "/other", "/home/u/", ""]), "/home/u"])
    elif k < .70: cases.append(["text_hint", R.choice(list(P.TEXT_HINTS) + ["zzz"])])
    elif k < .74: cases.append(["parse_prefixes", R.choice(["AMZ, NF, EN -", "off", " both ", "a,\nb ,, c", "", "re:^x,y", "\n", ",,"])])
    elif k < .86: cases.append(["clean_with", R.choice(NAMES), R.sample(ENTRIES, R.randint(0, 4))])
    elif k < .88: cases.append(["group_order_for", R.choice(["name", "size", "provider", "", "x"])])
    elif k < .90: cases.append(["is_light", R.choice(["on", "off", "auto", "x"]), R.choice([0, 1024, 4095, 4096, 16000]), R.choice([0, 1, 2, 3, 8])])
    elif k < .93:
        rows = [{"id": i, "name": R.choice(["b", "A", "c", "ä", "Z", "", "a"])} for i in range(R.randint(0, 8))]
        if R.random() < .2 and rows: del rows[0]["name"]
        cases.append(["order_channels", rows, R.choice(["name", "x", ""]), [R.randrange(8) for _ in range(R.randint(0, 3))], R.random() < .5])
    elif k < .97:
        tr = [{"type": R.choice(["audio", "audio", "video", "sub"]), "lang": R.choice(["en", "eng", "de", "", None, "EN-GB"]), "demux-channel-count": R.choice([2, 6, 8, 0, None, "6", "x", 2.5]), "selected": R.random() < .3, "id": R.choice([1, 2, 3, 0, None])} for _ in range(R.randint(0, 5))]
        if R.random() < .1: tr.append("junk")
        cases.append(["surround_pick", tr, R.choice(["auto", "en", "de", "EN", "e"])])
    elif k < .985: cases.append(["describe_totals", R.choice([0, 1, 2, 1234, 12345678]), R.choice([0, 1, 5]), R.choice([0, 1, 910])])
    elif k < .995: cases.append(["parse_totals", R.choice(["1,2,3", "1,2", "a,b,c", "", "1, 2 ,3", "1,2,3,4", "-1,2,3", "1_0,2,3"])])
    else: cases.append(["clean_hex", R.choice(["#1A2B3C", "1a2b3c", "abc", "#ABC", "xyz", "", "  #fff ", "##fff", "12345", "1234567", "\u0661\u0662\u0663"])])
cases.append(["set_fonts", ["Noto Sans", "inter", "Comic Sans", "FIRA CODE"]])
cases.append(["rows_for", "appearance"])
json.dump(cases, open("prefs_cases.json", "w"))
print(len(cases), "cases")
