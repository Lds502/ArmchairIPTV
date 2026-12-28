"""Scenarios for logos.py: a folder of pictures (made fresh for each), looked up by channel name, with and without the fuzzy search."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "300"))
STEMS = ["BBC One", "bbc-two-uk", "BBC One UK", "ITV1", "itv 2", "Channel 4", "Sky Sports Main Event", "Sky Sports", "CNN", "cnn-us", "5", "Five", "E4", "Film4 +1", "ESPN 2", "ESPN Two", "Ünïcode", "a", "TF1", "Canal+", "Disney Channel", "disney-channel-de", "BBC Three", "x.y.z", ".hidden", "Dave", "ESPN", "NBC"]
EXTS = [".png", ".PNG", ".jpg", ".jpeg", ".webp", ".svg", ".gif", ".txt", "", ".Png"]
QUERY = ["BBC One", "BBC One HD", "BBC 1", "UK: BBC One FHD", "[UK] BBC Two", "bbc_one_hd", "ITV 1", "ITV One", "ITV2 HD", "CNN International", "Sky Sports Main Event UHD", "Sky Sports Football", "ESPN 2", "ESPN Two HD", "ESPN3", "Channel 5", "Five HD", "E4 Extra", "(DE) Disney Channel", "FR| TF1 4K", "TF1 Séries", "ünïcode", "Nothing Here", "", "A", "NBC Sports", "dave ja vu", "BBC 3", "BBC Three [HD]", "HD", "BBC One - HD - 50 FPS", "CNN US", "cnn", "BBC Two"]
cases = []
for _ in range(N):
    dirs = ["", "sub", "sub/deep", "other", ".hid", "z/y/x"]
    files = []
    for _ in range(R.randint(0, 14)):
        files.append(R.choice(dirs) + ("/" if False else "") + "|" + R.choice(STEMS) + R.choice(EXTS))
    ops = []
    for _ in range(R.randint(3, 25)):
        r = R.random()
        if r < .45: ops.append(["find", R.choice(QUERY)])
        elif r < .65: ops.append(["pick", R.choice(QUERY), R.choice(["", "http://x/y.png"])])
        elif r < .80: ops.append(["configure", R.choice(["", "a", "~", "~/pics", " a "]), R.random() < .5, R.random() < .5])
        elif r < .90: ops.append(["add", R.choice(dirs) + "|" + R.choice(STEMS) + R.choice(EXTS)])
        elif r < .95: ops.append(["remove"])
        else: ops.append(["active"])
    cases.append({"files": files, "fuzzy": R.random() < .6, "first": R.random() < .5, "ops": ops})
json.dump(cases, open("__WORK__/logos_cases.json", "w"))
print(len(cases), "scenarios")
