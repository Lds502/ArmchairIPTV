"""Scenarios for EpgFetcher (the queue: newest first, pending ids, the 200 cap), ArtCache (files on disk) and check_guide_link."""
import base64, gzip, json, os, random, zlib
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "150"))
cases = []
for n in range(N):
    t = R.choice(["queue", "queue", "art", "link", "link"])
    if t == "queue":
        keys = list(range(R.choice([3, 8, 40, 260])))
        ops = [["req", -1]]
        for _ in range(R.randint(3, 40)):
            r = R.random()
            if r < .6: ops.append(["req", R.choice(keys)])
            elif r < .75 and len(keys) > 100: ops.extend([["req", k] for k in range(R.randint(1, 250))])
            else: ops.append(["step"])
        cases.append({"t": t, "fail": R.sample(keys, k=min(len(keys), R.randint(0, 3))), "ops": ops})
    elif t == "art":
        urls = ["http://img.example/%d.jpg" % i for i in range(4)] + ["https://image.tmdb.org/t/p/original/abc.jpg", "https://image.tmdb.org/t/p/w500/def.jpg", "ftp://x/y.jpg", "", "http://img.example/bad.jpg", "http://img.example/empty.jpg", "http://img.example/é" + "x" * 130 + ".jpg", "http://img.example/val.jpg", "file:///etc/passwd"]
        ops = []
        for _ in range(R.randint(3, 20)):
            r = R.random()
            if r < .75: ops.append(["req", R.choice(urls), R.choice(["poster", "poster", "backdrop", "logo"])])
            else: ops.append(["local", R.choice(urls), R.choice(["poster", "backdrop"])])
        cases.append({"t": t, "ops": ops})
    else:
        tv = b'<?xml version="1.0"?><tv><channel id="a"><display-name>A</display-name></channel></tv>'
        big = tv + b" " * 300000
        bodies = [tv, gzip.compress(tv), b"<HTML><body>hi</body></HTML>", b"", b"x", b"<", b"hello world", gzip.compress(tv)[:20], b"\x1f\x8bnot gzip", b"junk" * 40000 + tv,
                  gzip.compress(b"x" * 100000 + tv), gzip.compress(b"<programme>" + b"y" * 70000), gzip.compress(b"nothing here"), gzip.compress(tv) + b"trailing junk",
                  b" " * 100 + b"<TV>", b"<channel", b"<programme start=1>", gzip.compress(b"<html>" + b"a" * 100), zlib.compress(tv), tv[:3]]
        b = R.choice(bodies)
        cases.append({"t": t, "status": R.choice([200, 200, 200, 404, 500]), "fail": R.choice([None, None, None, "Timeout", "ConnectionError", "RequestException"]), "body": base64.b64encode(b).decode()})
json.dump(cases, open("fetch_cases.json", "w"))
print(len(cases), "scenarios")
