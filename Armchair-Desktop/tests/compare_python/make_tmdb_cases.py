"""Scenarios for tmdb.py: provider names to search titles, merging, and the client against a made-up TMDB with a disk cache and a moving clock."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "300"))
NAMES = ["EN - This City Is Ours (2025) (GB)", "4K-A+ - Dune: Part Two (2024)", "AMZ | The Boys S04E02", "[UK] Sherlock", "NF - Stranger Things (2016) [4K]", "Plain Film", "  Spaced   Out  Name  ", "US: House (HD)", "(2001) Bare Year", "Film (1899)", "Film (2100)",
         "FHD - X - Y - Z - Title", "DE | Tatort - S12 E03 - Folge", "Movie (UK) (HD) (4K)", "Show (multi-subs)", "Show (Dual Audio)", "A | B | C | Name", "", None, "***", " - : | ", "Ünïcödé Tïtle (2020)", "The Wire S01E01 - Pilot", "Movie {tag} Name [x]", "ABCDEFGHIJKLM - Long Prefix Name", "EN-US - Title", "N: Name 1999", "Fast (2001) And (2005)"]
TITLES = ["Episode 3", "episode 12", "Ep. 4", "Folge 2", "Épisode 5", "episodio 7", "Pilot", "", None, "Show Name - S01E03 - Episode 3", "Show S1E3 - ", "The Real Title", "Episode", "Ep 2 extra", "  Episode 9  ", "Show S01E03 - Name"]
def val(): return R.choice(["", "x", "A plot.", " ", None, 0, 12, "7.5", "Drama"])
cases = []
for _ in range(N):
    t = R.random()
    if t < .25:
        cases.append({"type": "pure", "names": [R.choice(NAMES) for _ in range(6)], "titles": [R.choice(TITLES) for _ in range(6)],
                      "picks": [[val(), val(), R.choice(["fill", "prefer"])] for _ in range(6)],
                      "merges": [[{k: val() for k in ("plot", "cast", "director", "genre", "rating", "year", "duration", "backdrop") if R.random() < .6}, {k: val() for k in ("plot", "cast", "director", "genre", "rating", "year", "duration", "backdrop") if R.random() < .6}, R.choice(["fill", "prefer"])] for _ in range(4)],
                      "eps": [[[{"season": R.choice([1, 2, "1", None, 0]), "num": R.choice([1, 2, 3, "2", None]), "title": R.choice(TITLES), "plot": val(), "dur": val(), "air": val(), "own_picture": R.random() < .3, "icon": "old"} for _ in range(R.randint(0, 5))],
                               {str(s): {str(n): {"title": R.choice(["Real", "", None]), "plot": val(), "still": R.choice(["", "http://i/{size}/a.jpg", None]), "dur": val(), "air": val()} for n in range(1, 4) if R.random() < .7} for s in (1, 2) if R.random() < .8},
                               R.choice(["fill", "prefer"])] for _ in range(3)]})
    else:
        ids = [R.randrange(100, 140) for _ in range(5)]
        world = {"search": {}, "details": {}, "seasons": {}, "errors": {}}
        for q in ["This City Is Ours", "Dune: Part Two", "The Boys", "Sherlock", "Stranger Things", "Plain Film", "House", "Name", "Title"]:
            if R.random() < .7:
                world["search"][q] = [{"id": R.choice(ids), "release_date": R.choice(["2024-03-01", "2025-01-01", "", "1999-12-31", "2023-05-05"]) if R.random() < .6 else None, "first_air_date": R.choice(["2016-07-15", "", "2024-01-01"]), "name": q} for _ in range(R.randint(1, 4))]
        for i in ids:
            for kind in ("movie", "tv"):
                if R.random() < .75:
                    d = {"overview": R.choice(["A plot.", "", None]), "credits": R.choice([{"cast": [{"name": "Actor %d" % j} for j in range(R.randint(0, 11))] + [{"name": ""}], "crew": [{"job": "Director", "name": "Dir A"}, {"job": "Writer", "name": "W"}, {"job": "Director", "name": "Dir B"}]}, {}, None, {"cast": []}]),
                         "genres": [{"name": g} for g in R.sample(["Drama", "Action", "Comedy", ""], R.randint(0, 3))], "vote_average": R.choice([7.84, 0, None, 5, "6.25", 9.95]), "release_date": R.choice(["2024-03-01", "", None]), "first_air_date": R.choice(["2016-07-15", "", None]),
                         "runtime": R.choice([0, 45, 59, 60, 125, None, "90", 3601]), "episode_run_time": R.choice([[], [42], [60, 30], None]), "created_by": R.choice([[{"name": "Creator"}, {"name": ""}], [], None]), "backdrop_path": R.choice(["/bd.jpg", None, ""])}
                    world["details"]["%s:%d" % (kind, i)] = d
            for s in (0, 1, 2, 3):
                if R.random() < .6:
                    world["seasons"]["tv:%d:%d" % (i, s)] = {"episodes": [{"episode_number": n, "name": R.choice(["Ep", "", None]), "overview": R.choice(["p", None]), "still_path": R.choice(["/s.jpg", None]), "runtime": R.choice([45, 0, None, 61]), "air_date": R.choice(["2020-01-02", None, "2020-01-02T10:00"])} for n in range(1, R.randint(1, 5))] + ([{"episode_number": "x"}] if R.random() < .2 else [])}
        if R.random() < .2: world["errors"]["/search/tv"] = R.choice(["TMDB does not accept that API key", "TMDB says too many requests, try again in a moment", "Can't reach TMDB: it timed out"])
        if R.random() < .1: world["errors"]["/movie/"] = "TMDB answered 500"
        ops = []
        for _ in range(R.randint(3, 18)):
            r = R.random()
            if r < .30: ops.append(["for_title", R.choice(["movie", "tv"]), R.choice(NAMES), R.choice([None, None, 2024, 2016, 1999]), R.choice([None, None, None, R.choice(ids), str(R.choice(ids)), " 5 ", "0", "x", -3, 5.0])])
            elif r < .45: ops.append(["for_episodes", R.choice(NAMES), R.choice([None, 2016]), [R.randrange(-1, 4) for _ in range(R.randint(0, 3))], R.choice([None, R.choice(ids), "x"])])
            elif r < .53: ops.append(["find", R.choice(["movie", "tv"]), R.choice(["This City Is Ours", "Sherlock", "Name", "", "Nothing Here"]), R.choice([None, 2024, 2016, 2025, 2023])])
            elif r < .60: ops.append(["details", R.choice(["movie", "tv"]), R.choice(ids + [999])])
            elif r < .66: ops.append(["season", R.choice(ids + [999]), R.choice([0, 1, 2, 5])])
            elif r < .72: ops.append(["check"])
            elif r < .86: ops.append(["advance", R.choice([60, 86400, 86400 * 3, 86400 * 31])])
            elif r < .92: ops.append(["reopen", R.choice(["en-GB", "de-DE", ""]), R.choice(["abc", " abc ", "", "k y&"])])
            else: ops.append(["search_title", R.choice(NAMES)])
        cases.append({"type": "client", "world": world, "ops": ops, "cache": R.random() < .8, "lang": R.choice(["en-GB", "de-DE"]), "key": R.choice(["abc", " k e y ", "a&b/c"])})
json.dump(cases, open("__WORK__/tmdb_cases.json", "w"))
print(len(cases), "scenarios")
