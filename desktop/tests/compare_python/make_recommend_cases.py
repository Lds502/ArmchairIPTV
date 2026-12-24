"""Scenarios for recommend.py: the facets of a title, the viewing memory (Taste), the profile and ranking, the metadata cache and its fetcher."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "500"))
W0 = 1790000000.0
GENRES = ["Action", "Drama", "Thriller", "Comedy", "sci-fi", "Komödie", "Action, Drama", "Action / Comedy", "Drama and Thriller", "Crime | Mystery", "Horror;Thriller", "Romance & Comedy", "x" * 45, "", None, " Western ", "ACTION", "Brandy", "Sandy and Candy"]
PEOPLE = ["Tom Hanks, Meg Ryan", "A, B, C, D, E, F, G, H", "Ridley Scott", "J. Doe and K. Roe", "", None, "Nolan / Villeneuve / Scott", "Åsa Müller"]
NAMES = ["NF - Stranger Things", "AMZ - The Boys", "[UK] - Doctor Who", "UK: Sherlock", "US | House", "(GB) Film", "Foo (US) (FR)", "Plain Title", "ATV+ - Ted Lasso", "DSNP: Andor", "BBC - Planet Earth", "XYZ123 - Odd", "NF-Dark", "  NF  -  Padded", "", None, "(gb) lower", "(USA) three", "[nf]: x", "C4 | Humans", "Apple TV+ - Show"]
COUNTRY = ["UK", "United States", "GB, FR", "france", "", None, "Narnia", "usa / canada", "a" * 31, "xx", "Korea, Japan, Italy, Spain", "ITALY"]
def meta():
    m = {}
    for k, vals in (("genre", GENRES), ("cast", PEOPLE), ("director", PEOPLE), ("name", NAMES), ("country", COUNTRY),
                    ("year", ["1999", "2005-01-01", "", " 1987 ", "abc", "20", "2024", None, "19999", "\u0661\u0669\u0669\u0669"]), ("rating", [7.5, "8", 0, None, "x", 10, 12, -3, "6.2", ""])):
        if R.random() < .7: m[k] = R.choice(vals)
    return m
def entry(i):
    e = {"kind": R.choice(["movie", "series"]), "id": R.choice([str(i), i, "m%d" % i]), "frac": R.choice([0, 0.1, 0.5, 0.84, 0.85, 1, 0.3333, 0.9]), "done": R.choice([[], ["s1e1"], ["a", "b", "c"], []])}
    e.update({k: v for k, v in meta().items() if v})
    e["at"] = W0 - R.choice([0, 3600, 86400, 86400 * 30, 86400 * 200])
    if R.random() < .2: e["cat"] = R.choice(["Action", "Drama", "UK"])
    return e
cases = []
for _ in range(N):
    t = R.random()
    if t < .55:
        init = R.choice(["", "[]", "not json", "{}", json_dump := json.dumps([entry(i) for i in range(R.randint(0, 10))] + ([{"kind": "movie"}, 5, {"kind": "x", "id": 1}] if R.random() < .3 else []))])
        ops = []; ids = list(range(1, 12))
        for _ in range(R.randint(4, 40)):
            r = R.random()
            if r < .30: ops.append(["record", R.choice(["movie", "series"]), R.choice([R.choice(ids), str(R.choice(ids)), "m3", 0, ""]), meta(), R.choice([0, 0.2, 0.61, 0.5, 0.8, 1, 1.5, -1, 0.3333333]), R.choice(["", "s1e1", "s1e2", "s1e3"]), R.choice(["", "Action"]), R.choice([None, W0 + R.randrange(0, 1000)]), R.random() < .1])
            elif r < .36: ops.append(["clear", R.choice([0, 0, 3600, 86400, 86400 * 400]), R.choice([None, W0 + 5])])
            elif r < .42: ops.append(["fill_meta", {"%s:%s" % (k, i): meta() for k in ("movie", "series") for i in ids if R.random() < .5}])
            elif r < .50: ops.append(["missing_meta"])
            elif r < .56: ops.append(["seen"])
            elif r < .60: ops.append(["ready"])
            elif r < .66: ops.append(["top_cats", R.choice(["movie", "series"]), R.choice([1, 4])])
            elif r < .80: ops.append(["profile", R.choice([None, W0, W0 + 86400 * 100]), R.choice([None, "movie", "series"])])
            elif r < .86: ops.append(["advance", R.choice([1, 29, 31, 100])])
            elif r < .90: ops.append(["allow", R.random() < .8])
            elif r < .94: ops.append(["reload"])
            else:
                pool = [{"kind": R.choice(["movie", "series", None]), "id": R.randrange(1, 15), "name": R.choice(NAMES), "sub": R.choice(["", "2019", None]), "rating": R.choice([0, 5, 8, "7", "x", None]),
                         **{k: v for k, v in meta().items() if k in ("genre", "cast", "director", "year", "country") and v}} for _ in range(R.randint(0, 40))]
                ops.append(["rank", pool, R.choice([None, "movie", "series"]), R.choice([3, 80]), R.choice([0, 0, 6, 8.5]), R.random() < .5])
        cases.append({"type": "taste", "init": init, "ops": ops, "now": W0})
    elif t < .75:
        cases.append({"type": "pure", "metas": [meta() for _ in range(R.randint(3, 12))], "entries": [entry(i) for i in range(R.randint(0, 6))], "values": [R.choice(GENRES + COUNTRY + PEOPLE) for _ in range(5)]})
    elif t < .88:
        ops = []
        for _ in range(R.randint(1, 30)):
            r = R.random(); k = "p:movie:%d" % R.randrange(1, 12)
            if r < .6: ops.append(["put", k, {x: R.choice(["Drama", "x" * 300, "", None, 5, "7.1"]) for x in ("genre", "cast", "director", "year", "rating", "country", "other") if R.random() < .6}])
            elif r < .8: ops.append(["get", k])
            elif r < .9: ops.append(["has", k])
            else: ops.append(["reload"])
        cases.append({"type": "cache", "ops": ops, "preload": R.random() < .4})
    else:
        keys = ["a%d" % i for i in range(R.randint(1, 15))]
        cases.append({"type": "fetch", "batches": [[{"k": R.choice(keys), "fail": R.random() < .25, "meta": {"genre": R.choice(["Drama", "Action"])}} for _ in range(R.randint(0, 8))] for _ in range(R.randint(1, 3))], "limit": R.choice([2, 40])})
json.dump(cases, open("__WORK__/recommend_cases.json", "w"))
print(len(cases), "scenarios")
