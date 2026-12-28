"""Scenarios for the channel grid's model (model.py): rows, guides arriving, days, catch-up channels, batching, a clock that moves."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "400"))
W0 = 1790000000.0
def sid_pool(n): return [R.choice([R.randrange(1, 40), "s%d" % R.randrange(40), str(R.randrange(1, 40))]) for _ in range(n)]
def channel(sid):
    c = {"id": sid, "name": R.choice(["BBC One", "ITV", "Ch 4", "ä Kanal", ""]), "num": R.choice([1, 2, "3", 40, None]), "icon": R.choice(["", "http://x/i.png", None])}
    r = R.random()
    if r < .35: c["raw"] = {"tv_archive": R.choice([1, "1", 0, "0", "x", None]), "tv_archive_duration": R.choice([3, "5", 0, 30, "z", None, -2])}
    elif r < .4: c["raw"] = None
    return c
def progs(now, many=True):
    out = []; t = now - R.choice([0, 3600, 86400 * 2, 86400 * 7]) + R.choice([0, 600, -900])
    for _ in range(R.randint(0, 14 if many else 4)):
        if R.random() < .25: t += R.choice([600, 1800, 7200])
        d = R.choice([900, 1800, 2700, 3600, 5400, 86400])
        out.append({"title": R.choice(["News", "Film", "Soap", ""]), "desc": "", "start": t, "stop": t + d})
        t += d - R.choice([0, 0, 600])
    if R.random() < .3: R.shuffle(out)
    return out
cases = []
for _ in range(N):
    ops = []; now = W0 + R.choice([0, 1234, 900, 43200, 3 * 3600 + 17])
    sids = sorted(set(map(json.dumps, sid_pool(R.randint(1, 8)))))
    sids = [json.loads(s) for s in sids]
    rows = [channel(s) for s in sids]
    if R.random() < .1: rows.append(channel(sids[0]))           # a channel twice
    favs = [s for s in sids if R.random() < .3]
    for _ in range(R.randint(5, 40)):
        r = R.random(); sid = R.choice(sids + ["nope", 999])
        if r < .06: ops.append(["set_rows", [channel(s) for s in R.sample(sids, R.randint(0, len(sids)))] if R.random() < .8 else rows, [s for s in sids if R.random() < .3]])
        elif r < .26:
            info = {}
            if R.random() < .9: info["now"] = R.choice(["News", "", None, "Film"])
            if R.random() < .9: info["next"] = R.choice(["Soap", "", None])
            if R.random() < .85: info["progs"] = progs(now)
            if R.random() < .6: info["until_ts"] = now + R.choice([-100, 60, 3600, 86400])
            ops.append(["set_epg", sid, info])
        elif r < .31: ops.append(["set_week", sid, progs(now)])
        elif r < .38: ops.append(["set_day", R.choice([0, 0, 1, 2, 6, 7, -1, -3, -7, -8, -100, 100])])
        elif r < .42: ops.append(["set_fav", sid, R.random() < .5])
        elif r < .44: ops.append(["clear_epg"])
        elif r < .64: ops.append(["data", R.randrange(-1, len(rows) + 2), R.choice(["NAME", "NUM", "ICON", "NOW", "NEXT", "FAV", "BLOCKS"])])
        elif r < .74: ops.append(["blocks", R.randrange(-1, len(rows) + 2)])
        elif r < .82: ops.append(["advance", R.choice([1, 30, 900, 1801, 3600, 86400, 40000])])
        elif r < .86: ops.append(["batch", R.choice([0, 0, 50, 200])])
        elif r < .90: ops.append(["flush"])
        elif r < .94: ops.append(["window"])
        elif r < .97: ops.append(["archive_days", sid])
        else: ops.append(["day_start", R.choice([-3, 0, 1, 7])])
    cases.append({"now": now, "rows": rows, "favs": favs, "ops": ops})
json.dump(cases, open("__WORK__/model_cases.json", "w"))
print(len(cases), "scenarios")
