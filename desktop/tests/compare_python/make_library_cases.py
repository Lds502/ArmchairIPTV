import json, random
random.seed(11)
C = []
URLS = ["http://a/1.mkv", "http://a/2.mp4", "file:///r/x.ts", "http://b/ep9", ""]
IDS = [1, 2, "3", 7, "x", 2.0]
def row(): return {"id": random.choice(IDS), "name": random.choice(["A", "Zé", ""]), "kind": random.choice(["movie", "series"]), "extra": random.choice([1, None, "q"])}
INIT_R = [None, "", "bad", "{}", "5", json.dumps([{"url": "http://a/1.mkv", "pos": 50.5, "at": 10}, 5, {"title": "no url"}, {"url": "http://a/2.mp4", "pos": 99, "extra": 1}])]
INIT_C = [None, "x", "[]", json.dumps([{"id": 1, "name": "A", "_at": 5}, {"id": 2}, {"name": "no id"}, 3])]
INIT_S = [None, "x", "[]", "{}", json.dumps({"last": {"s1": ["e1", 100]}, "seen": {"e1": 50, "e2": 60}}), json.dumps({"last": 5, "seen": []}), json.dumps({"last": {"a": ["e", 0], "b": ["f", 7]}, "seen": {"k": 0}})]
def ops(kind, n):
    out = []; now = 1000.0
    for _ in range(n):
        now += random.choice([0, 1, 20, 70, 400])
        if kind == "resume":
            m = random.choice(["update", "update", "update", "get", "remove", "items", "clear", "new"])
            if m == "update": a = [random.choice(URLS), random.choice(["T", "Zé"]), random.choice(["movie", "recording"]), random.choice([0, 10, 29.99, 30, 31.25, 50.05, 100.35, 2000.5]), random.choice([0, 100, 3600.0, 5000.25]), now]
            elif m in ("get", "remove"): a = [random.choice(URLS)]
            elif m == "clear": a = [random.choice([0, 60, 500, 100000]), now]
            else: a = []
        elif kind == "continue":
            m = random.choice(["add", "add", "add", "remove", "items", "clear", "new"])
            if m == "add": a = [row(), now]
            elif m == "remove": a = [random.choice(IDS)]
            elif m == "clear": a = [random.choice([0, 60, 500, 100000]), now]
            else: a = []
        else:
            m = random.choice(["note_last", "note_last", "last_episode", "mark_seen", "mark_seen", "is_seen", "clear", "new"])
            if m == "note_last": a = [random.choice(["s1", "s2", "s3", ""]), random.choice(["e1", "e2", "e3", ""]), now]
            elif m == "last_episode": a = [random.choice(["s1", "s2", "s3"])]
            elif m == "mark_seen": a = [random.choice(["e1", "e2", "e3", "e4", ""]), now]
            elif m == "is_seen": a = [random.choice(["e1", "e2", "e9"])]
            elif m == "clear": a = [random.choice([0, 60, 500, 100000]), now]
            else: a = []
        out.append([m] + a)
    return out
for i in range(600):
    k = random.choice(["resume", "continue", "show"])
    init = random.choice({"resume": INIT_R, "continue": INIT_C, "show": INIT_S}[k])
    C.append({"k": k, "init": init, "priv": random.random() < .15, "ops": ops(k, random.randint(3, 25))})
# the cap
C.append({"k": "resume", "init": None, "priv": False, "ops": [["update", "http://x/%d" % i, "T", "movie", 40 + i, 0, 1000.0 + i] for i in range(80)]})
C.append({"k": "continue", "init": None, "priv": False, "ops": [["add", {"id": i, "name": "n"}, 1000.0 + i * 100] for i in range(60)]})
C.append({"k": "show", "init": None, "priv": False, "ops": [["mark_seen", "e%d" % i, 1000.0 + (i * 7919) % 5000] for i in range(3100)] + [["note_last", "s%d" % i, "e1", 1000.0 + (i * 31) % 900] for i in range(320)]})
json.dump(C, open("__WORK__/library_cases.json", "w"))
print(len(C), "library scenarios")
