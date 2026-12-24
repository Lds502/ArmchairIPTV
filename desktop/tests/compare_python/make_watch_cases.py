import json, random
random.seed(5)
C = []
IDS = [1, 2, 3, 5, 8, 13]
def rid(): return random.choice(IDS)
def item(kind):
    d = {}
    for k in ["name", "title", "stream_icon", "cover", "container_extension", "category_id", "extra"]:
        if random.random() < .5: d[k] = random.choice(["A", "B", "", None, "Zé", 5, 0])
    d["stream_id" if kind != "series" else "series_id"] = random.choice([1, 2, 3, 4, "7", None, 2.0, True, "x"])
    if random.random() < .2: d["series_id" if kind != "series" else "stream_id"] = random.choice([1, 2, 3])
    return d
def tid(): return random.choice([None, None, 1, 2, 3, 5, 99])
INITS_W = [
    None, "", "not json", "[]", "5", "null", "{}",
    json.dumps({"movies": [1, 2, True, "x", 2.5, None], "episodes": {"1": [[1, 2], [1, 2], [True, 3], [1], "a", [1, 2, 3], [1, "2"]], "x": [[1, 1]], "٣": [[2, 2]], " 4 ": [[4, 4]], "5": "no"}}),
    json.dumps({"trakt_movies": [3, 1, 2], "local_movies": [2, 9, False], "trakt_episodes": {"2": [[1, 1], [1, 2]]}, "local_episodes": {"2": [[1, 2], [2, 1]], "7": []},
                "local_movie_streams": [4, 5], "local_series_streams": 5, "local_episode_streams": [1, None], "local_shows": [3], "synced_shows": [3, 4],
                "local_items": [{"name": "Old", "_kind": "vod", "stream_id": 4, "_tmdb_id": 2}, 5, "x", {"_kind": "series", "series_id": 9}],
                "trakt_movie_titles": {"1": "One", "x": "bad", "2": 5, "3": None}, "trakt_show_titles": {"4": "Four"}, "last_sync_at": 123}),
    json.dumps({"last_sync_at": "77", "trakt_movies": [1], "local_items": "no"}), json.dumps({"last_sync_at": "bad"}), json.dumps({"last_sync_at": 12.9, "trakt_episodes": {"1": [[1, 1]]}, "episodes": {"2": [[2, 2]]}}),
    json.dumps({"trakt_episodes": {}, "episodes": {"2": [[2, 2]]}}), json.dumps({"trakt_episodes": {"01": [[1, 1]], "1": [[2, 2]]}}),
]
def w_ops(n):
    ops = []
    for _ in range(n):
        m = random.choice(["mark_movie_local", "unmark_movie", "mark_episode_local", "pending_trakt_pushes", "mark_movie_synced", "mark_episode_synced", "unmark_episode",
                           "is_movie_watched", "is_episode_watched", "show_watched_count", "mark_movie_local_by_stream", "unmark_movie_by_stream", "is_movie_watched_by_stream",
                           "mark_series_local_by_stream", "unmark_series_by_stream", "is_series_watched_by_stream", "mark_episode_local_by_stream", "unmark_episode_by_stream",
                           "is_episode_watched_by_stream", "mark_show_local", "unmark_show", "pending_show_pushes", "mark_show_synced", "add_local_item", "remove_local_item",
                           "local_watched_items", "replace", "trakt_title", "clear", "new", "episodes_for"])
        if m in ("mark_movie_local", "unmark_movie", "mark_movie_synced", "mark_movie_local_by_stream", "unmark_movie_by_stream", "mark_series_local_by_stream", "unmark_series_by_stream",
                 "mark_episode_local_by_stream", "unmark_episode_by_stream", "mark_show_local", "unmark_show", "mark_show_synced"): a = [rid()]
        elif m in ("is_movie_watched", "is_movie_watched_by_stream", "is_series_watched_by_stream", "is_episode_watched_by_stream", "show_watched_count"): a = [random.choice([None] + IDS)]
        elif m == "episodes_for": a = [rid()]
        elif m in ("mark_episode_local", "mark_episode_synced", "unmark_episode"): a = [rid(), random.choice([1, 2]), random.choice([1, 2, 3])]
        elif m == "is_episode_watched": a = [random.choice([None] + IDS), random.choice([None, 1, 2]), random.choice([None, 1, 2, 3])]
        elif m == "add_local_item":
            kind = random.choice(["vod", "series"]); a = [item(kind), kind, tid()]
        elif m == "remove_local_item": a = [random.choice(["vod", "series"]), tid(), random.choice([None, 1, 2, 3, 4, 9, "7"])]
        elif m == "replace":
            a = [random.sample(IDS, random.randint(0, 4)), [[s, [[random.choice([1, 2]), random.choice([1, 2, 3])] for _ in range(random.randint(0, 3))]] for s in random.sample(IDS, random.randint(0, 3))],
                 random.choice([None, [[1, "T1"], [2, "T2é"]], []]), random.choice([None, [[3, "S3"]], []])]
        elif m == "trakt_title": a = [rid(), random.choice(["series", "movie", "x"])]
        else: a = []
        ops.append([m] + a)
    return ops
def wl_ops(n):
    ops = []
    for _ in range(n):
        m = random.choice(["replace", "has_movie", "has_show", "add_movie_local", "add_show_local", "pending_trakt_pushes", "mark_movie_synced", "mark_show_synced", "remove_movie", "remove_show", "clear", "new"])
        if m == "replace": a = [random.sample(IDS, random.randint(0, 4)), random.sample(IDS, random.randint(0, 4))]
        elif m in ("has_movie", "has_show", "remove_movie", "remove_show"): a = [tid(), random.choice([None, 1, 2, 3, 4, "7", 2.0, True])]
        elif m in ("add_movie_local", "add_show_local"): a = [item("vod" if m == "add_movie_local" else "series"), tid()]
        elif m in ("mark_movie_synced", "mark_show_synced"): a = [rid()]
        else: a = []
        ops.append([m] + a)
    return ops
INITS_WL = [None, "x", "[]", json.dumps({"movies": [{"name": "A", "_tmdb_id": 1, "stream_id": 5}, 5, {"_tmdb_id": 2}], "shows": [{"series_id": 3, "_tmdb_id": 3}], "trakt_movies": [9, 1, True],
                                          "trakt_shows": [3], "last_sync_at": 5}), json.dumps({"movies": "no", "last_sync_at": None})]
def eps_info():
    def ep(): return random.choice([{"id": random.choice([1, 2, 3, "4", "5", 6, 7, 8, 9, 10]), "season": random.choice([1, "2", None, 0, ""]), "episode_num": random.choice([1, 2, "3", None]),
                                      "title": random.choice(["T", "", None, 5]), "added": random.choice([0, 100, 200, "300", None, "x", 5.5, 400])}, {"id": None}, {"id": ""}, {}, 5, "x", None])
    def block(): return random.choice([[ep() for _ in range(random.randint(0, 3))], None, "abc", {}, 5, []])
    r = random.random()
    if r < .45: return {"episodes": {random.choice(["1", "2", "3"]): block() for _ in range(random.randint(1, 3))}}
    if r < .65: return {"episodes": block()}
    if r < .75: return {"episodes": random.choice([None, 5, "x", {}, []])}
    return random.choice([None, [], "x", {}, {"info": 1}, 5])
def rows():
    return [{"id": random.choice(["1", "2", "3", "4", "5", "6", "7", "8"]), "season": "1", "episode_num": "1", "title": "t", "added": random.choice([0, 10, 20, 30, 40])} for _ in range(random.randint(0, 5))]
def f_ops(n):
    ops = []
    for _ in range(n):
        m = random.choice(["follow", "unfollow", "is_followed", "ids", "snapshot", "new_ids", "due", "update", "update_rows", "seen", "with_new", "new"])
        sid = random.choice([1, 2, 3, "4", None, 2.0, True, "x"])
        if m == "follow": a = [{"series_id": random.choice([1, 2, 3, "4", None, 2.0, True]), "name": "S", "title": random.choice(["T", None]), "cover": "c", "stream_icon": None, "category_id": 3, "_tmdb_id": random.choice([None, 5]), "junk": 1}]
        elif m == "due": a = [random.choice([100, 150, 1000, 100.5]), random.choice([0, 10, 50, 100])]
        elif m == "update": a = [sid, eps_info(), random.choice([100, 150, 200, 1000, 55.5])]
        elif m == "update_rows": a = [sid, rows(), random.choice([100, 150, 200, 1000])]
        elif m == "seen": a = [sid] + random.choice([[], [None], [eps_info()]])
        elif m in ("unfollow", "is_followed", "snapshot", "new_ids"): a = [sid]
        else: a = []
        ops.append([m] + a)
    return ops
INITS_F = [None, "x", "[]", "{}", json.dumps({"1": {"snap": {"series_id": 1, "name": "A"}, "known": ["1", "2"], "new": [{"id": "9", "added": 5}], "primed": True, "checked": 50},
                                              "2": {"snap": {}, "known": [], "new": [], "primed": False, "checked": "70"}, "3": {"snap": "x"}, "4": 5, "5": {"snap": {"series_id": 5}}}),
           json.dumps({"1": {"snap": {"series_id": 1}, "known": "12", "new": "ab", "primed": 1}}), json.dumps({"1": {"snap": {"series_id": 1}, "known": [1, 2], "new": [{"id": "3", "added": "x"}, {"id": "4", "added": 2}], "primed": True}}),
           json.dumps({"1": {"snap": {"series_id": 1}, "new": [{"id": "a", "added": 3}]}, "2": {"snap": {"series_id": 2}, "new": [{"id": "b", "added": 9}]}, "3": {"snap": {"series_id": 3}, "new": [{"id": "c", "added": 3}]}})]
for init in INITS_W:
    for _ in range(14): C.append({"s": "watched", "init": init, "ops": w_ops(random.randint(3, 25))})
for _ in range(40): C.append({"s": "watched", "init": None, "ops": w_ops(30)})
for init in INITS_WL:
    for _ in range(25): C.append({"s": "watchlist", "init": init, "ops": wl_ops(random.randint(3, 20))})
for init in INITS_F:
    for _ in range(40): C.append({"s": "followed", "init": init, "pl": random.choice([None, "p1"]), "ops": f_ops(random.randint(3, 25))})
for _ in range(150): C.append({"s": "followed", "init": None, "ops": f_ops(30)})

# a followed series being watched over time: the first look learns, later looks find new episodes
def flow():
    ops = [["follow", {"series_id": random.choice([1, 2]), "name": "S"}]]
    t = 100
    for _ in range(random.randint(3, 14)):
        sid = random.choice([1, 2])
        t += random.choice([10, 100])
        r = random.random()
        if r < .45: ops.append(["update_rows", sid, [{"id": str(random.randint(1, 60)), "season": "1", "episode_num": "1", "title": "t", "added": random.randint(0, 99)} for _ in range(random.randint(0, 12))], t])
        elif r < .65: ops.append(["update", sid, {"episodes": {"1": [{"id": random.randint(1, 60), "title": "x", "added": random.randint(0, 99), "episode_num": 1} for _ in range(random.randint(1, 12))]}}, t])
        elif r < .75: ops.append(["seen", sid] + random.choice([[], [{"episodes": [{"id": random.randint(1, 60)}]}]]))
        elif r < .85: ops.append(["with_new"])
        elif r < .92: ops.append(["new_ids", sid])
        else: ops.append(["due", t, 50])
    return ops
for _ in range(400): C.append({"s": "followed", "init": None, "pl": random.choice([None, "p1"]), "ops": flow()})
for _ in range(400): C.append({"s": "rows", "ops": [["episode_rows", eps_info()]]})
json.dump(C, open("watch_cases.json", "w"), ensure_ascii=False)
print(len(C), "scenarios")
