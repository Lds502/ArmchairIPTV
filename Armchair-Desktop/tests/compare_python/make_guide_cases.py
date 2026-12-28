"""Scenarios for the Catalog class, part 2: the guide's clock, now/next, the week, catch-up and guide search."""
import base64, json, os, random, time as _t
R = random.Random(int(os.environ.get("SEED", "20261221")))
T0S = [1700000000, 1720000000, 1000000, 1735689600]
TITLES = ["The News", "Match of the Day", "Top Gear", "Strictly", "Late Film", "Σπορτ ΣΑΣ", "Das Boot", "Café Noir", "Kids Time", "ÀÉ Drama", "Doctor Who", "Quiz", "", "News at Ten"]
def b64(s): return base64.b64encode(s.encode()).decode()
def lt(ts): return _t.strftime("%Y-%m-%d %H:%M:%S", _t.localtime(ts))
def scenario():
    t0 = R.choice(T0S)
    err = R.choice([0, 0, 3600, -3600, 7200, -7200, 1800, 0])
    nch = R.randint(1, 14)
    live, short, table, xml_chan, scheds = [], {}, {}, {}, []
    for i in range(nch):
        sid = R.choice([100 + i, 100 + i, str(100 + i)])
        epg = "ch%d.uk" % i if R.random() < .85 else R.choice(["", None])
        row = {"stream_id": sid, "name": R.choice(["BBC %d" % i, "ITV %d" % i, "Σπορτ %d" % i, "Chan %d" % i]), "num": i + 1, "category_id": "1", "epg_channel_id": epg}
        if R.random() < .5: row["tv_archive"] = R.choice([1, "1", 0, "x", None]); row["tv_archive_duration"] = R.choice([3, "5", 0, 30, None, "z"])
        live.append(row)
        base = t0 - 7200 - R.randint(0, 3000)
        prog = []
        cur = base
        for k in range(R.randint(2, 14)):
            d = R.choice([1800, 3600, 2700, 5400, 900])
            prog.append((cur, cur + d, R.choice(TITLES), R.choice(["", "about the match", "Drama and more", "Σ desc"])))
            cur += d
        if R.random() < .15: prog = prog[:R.randint(0, 1)]
        ents = []
        for a, b, t, ds in prog:
            plain = R.random() < .15
            e = {"title": t if plain else b64(t), "description": ds if plain else b64(ds), "now_playing": R.choice([0, "0", 0, 0])}
            if plain: e["_plain"] = True
            m = R.random()
            if m < .75: e["start_timestamp"] = a + err; e["stop_timestamp"] = b + err
            elif m < .85: e["start_timestamp"] = str(a + err); e["stop_timestamp"] = str(b + err)
            elif m < .95: e["start"] = lt(a + err); e["end"] = lt(b + err)
            else: e["start"] = lt(a + err)[:16]; e["end"] = lt(b + err)[:16]
            if R.random() < .04: del e["stop_timestamp" if "stop_timestamp" in e else "end"]
            if R.random() < .03: e = R.choice(["x", None, 4])
            ents.append(e)
        # the entry on now is flagged by some providers
        if R.random() < .35:
            for e, (a, b, _, _) in zip(ents, prog):
                if isinstance(e, dict) and a + err <= t0 < b + err: e["now_playing"] = R.choice([1, "1", "true", "YES", True])
        short[str(sid)] = ents if R.random() < .85 else (None if R.random() < .5 else [])
        if R.random() < .6: table[str(sid)] = ents
        # the XMLTV guide has the same programmes at the right times (or some of them)
        if epg:
            sidx = len(scheds)
            keep = [p for p in prog if R.random() < .9]
            scheds.append({"starts": [float(a) for a, b, t, d in keep], "stops": [float(b) for a, b, t, d in keep], "titles": [t for a, b, t, d in keep], "descs": [d for a, b, t, d in keep]})
            xml_chan[epg] = sidx
            if R.random() < .2 and i > 0: xml_chan[epg] = R.randrange(len(scheds))     # a shared schedule
    d = {"live_streams": live, "short": short, "table": table, "fail": R.sample(["short_epg", "epg_table", "timeshift", "live_streams"], R.randint(0, 1)) if R.random() < .25 else [],
         "xml": {"loaded": R.random() < .85, "chan": xml_chan, "scheds": scheds, "max": R.choice([86400, 86400, 14400]), "fail": R.sample(["ensure_loaded", "programmes_in"], 1) if R.random() < .08 else []}}
    ops = []
    def ch():
        r = R.choice(live)
        return {"$chan": r}
    for _ in range(R.randint(6, 22)):
        c = R.random()
        if c < .25: ops.append(["now_next", R.choice([r["stream_id"] for r in live] + [999])])
        elif c < .4: ops.append(["week_progs", ch()])
        elif c < .45: ops.append(["archive_days", ch()])
        elif c < .55: a = t0 - R.randint(0, 90000) + R.choice([0, .4, .5, .6]); ops.append(["catchup_urls", ch(), a, a + R.choice([1800, 3600, 29, 31, 0, -60, 7200.7])])
        elif c < .7: ops.append(["search_guide", R.choice(["match", "NEWS", "film", "\u03c3\u03c0\u03bf\u03c1\u03c4", "\u03a3\u0391\u03a3", "  drama ", "", "x", "about"]), R.choice([60, 2, 5]), R.choice([False, True])])
        elif c < .78: ops.append(["xmltv_shift"])
        elif c < .84: ops.append(["start_detect"])
        elif c < .9:
            f = [[t0 + R.randint(-3600 * 4, 3600) + R.choice([0, 0, 600]), 0] for _ in range(R.randint(0, 3))]
            for p in f: p[1] = p[0] + R.choice([1800, 3600])
            ops.append(["guide_shift", f])
        elif c < .93: ops.append(["warm_search"])
        elif c < .97: ops.append(["advance", R.choice([60, 600, 3600, 100000])])
        else: ops.append(["live_index_names"])
    return {"data": d, "t0": float(t0), "ops": ops,
            "epg_shift": R.choice([None, None, None, 0, 3600, -1800.5]), "auto_shift": R.choice([None, None, None, 0.0, -3600.0]),
            "server_offset": R.choice([None, None, 7200.0, -3600.0, 0.0, 19800.5]), "has_xml": R.random() < .85}
cases = [scenario() for _ in range(int(os.environ.get("CASES", "900")))]
json.dump(cases, open("__WORK__/guide_cases.json", "w"), ensure_ascii=False)
print(len(cases), "scenarios,", sum(len(c["ops"]) for c in cases), "calls")
