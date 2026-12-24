import json, random
random.seed(77)
C = []
def add(fn, *a): C.append({"fn": fn, "args": list(a)})

URLS = [
    "http://example.com/live/1234.ts", "http://h.example:8080/live/user/pass/55.m3u8?token=abc&x=1",
    "https://cdn.example.org/a/b/c/d.mkv", "rtmp://x/y", "", "http://h/é/ü/日本.ts", "http://[::1]:80/a.ts",
    "http://a.b/c?profile=matroska&q=1", "HTTP://UPPER.EXAMPLE/PATH.TS", "http://x/a b/c\td", "http://x/line\nbreak/y.ts\n",
    "udp://@239.0.0.1:1234", "http://h/" + "a" * 600 + ".ts", "http://h/" + "ab/" * 300, "http://h/" + "x" * 5000,
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "   ", "1234567890", "ß straße STRASSE ſ K", "http://k.example/Kelvin\u212a.ts",
]
GOOD = [r"http://", r"^http:", r"(.*)\.ts$", r"(\d+)\.ts", r"[^/]+$", r"/live/", r"\?profile=\w+", r"(?i)\.TS$", r"(?P<n1>[a-z]+)://",
        r"^(\w+)://([^/:]+)", r"\.(ts|mkv|mp4)$", r"\bexample\b", r"\s+", r"x*", r"a*", r"\d{2,3}", r"(?s).+", r"[^\d]+", r"é+", r"\w+?\.", r"a|b"]
REPL = ["", "X", "\\1", "\\g<1>", "\\g<n1>", "\\0", "\\g<0>", "[\\1]", "\\\\", "\\n", "\\q", "\\g<", "\\g<>", "\\9", "\\12", "\\x", "é\\1",
        "\\.", "$1", "\\g<n1>-\\g<n1>", "\\400", "\\377", "\\08", "\\g<1a>", "\\g<é>", "\\g<999999999999>", "a\\", "\\g<1>\\g<2>\\g<3>", "\\8"]
CURATED = [
    "", "a", "abc", ".*", ".*.*X", r"\w*\w*X", r"a?a?a?aaa", r"(.*)\.(ts|mkv|mp4|avi|m3u8)$", r".*a{150}X", r"(\w+\s?)+$", r"(a|b)+", r"(a+)+",
    r"(?:ab)*", r"a|b", r"ab|ac", r"a|ab", r"a|b|\d", r"[ab]|c", r"(a)|b", r"(?:a|b)c", r"x(?=y)", r"x(?!y)", r"(?<=a)b", r"(?<!a)b", r"(?<=a+)b",
    r"(a)\1", r"(?P<n>a)(?P=n)", r"(a)(?(1)b|c)", r"(?(1)a)", r"(?>a)", r"a++", r"a*+", r"a*?", r"a??", r"a{2}", r"a{2,}", r"a{,2}", r"a{", r"a{1", r"a{}",
    r"a{3,2}", r"a{99999999999}", r"a{1073741823}", r"a{1073741822}", r"a**", r"a*+?", r"a{2}{3}", r"^*", r"$*", r"\b+", r"(", r")", r"(()", r"[", r"[a", r"[]", r"[]a]",
    r"[a-", r"[b-a]", r"[\d-z]", r"[a-\d]", r"[\w-]", r"[a\-z]", r"[^]", r"[^a]", r"[^ab]", r"[\bx]", r"[\Ax]", r"\\", "\\", r"\q", r"\8", r"\1", r"(a)\2", r"\x", r"\x4", r"\x41", r"\u00e9",
    r"\u00e", r"\U0001F600", r"\U00110000", r"\U0001F60", r"\N{EM DASH}", r"\N", r"\N{", r"\0", r"\01", r"\012", r"\0123", r"\377", r"\400", r"\123", r"\12", r"(?i)a", r"(?i)a(?s)", r"a(?i)",
    r"(?s)a", r"(?m)^a$", r"(?x) a b # c", r"(?x)a b|c d", r"(?a)\w+", r"(?u)\w+", r"(?L)a", r"(?au)a", r"(?i:a)b", r"(?i-s:a)", r"(?-i:a)", r"(?i-i:a)", r"(?i", r"(?", r"(?z)", r"(?#comment)a", r"(?#x",
    r"(?P<a>x)(?P<a>y)", r"(?P<1a>x)", r"(?P<é>x)", r"(?P<>x)", r"(?P<n", r"(?P=n)", r"(?P=x)", r"(?Pa)", r"(?P", r"(?<a)", r"(?<", r"(?'a'x)", r"(?:", r"(?:a", r"(?:a))", r"a)", r"(?(a)b)",
    r"(?(0)a)", r"(?(1", r"(?(1)a|b|c)", r"^", r"$", r"^$", r"\A\Z", r"\b", r"\B", r"(?m)^", r"(?m)$", r"a$", r"^a", r"(^a)", r"(?m)^a|b$", r"x*y*z*", r"x*", r"x+", r"x?", r".", r"(?s).", r"..",
    r"[^/]*/[^/]*/", r"\d+\.\d+", r"\s*", r"\S+", r"\W+", r"\D+", r"[\W\d]+", r"[^\W]+", r"[^\S]+", r"[\s\S]+", r"[\d\D]", r"(?a)[\W]+", r"(?i)[^a]", r"(?i)k", r"(?i)\u212a", r"(?i)é", r"é|è",
    r"日本", r"[日-本]", r"[^日]", r"\w", r"\w+", r"[\w.]+", r".+", r"(.+)", r"((a))", r"(a)(b)(c)", r"(a)|(b)", r"(a|b)", r"(a|b|c|d)", r"a(b|c)d", r"(a(b))", r"abc|abd|abe", r"ab|ab", r"|", r"a|", r"|a", r"(|a)",
    r"(?:)", r"(?:)*", r"()", r"()*", r"a(?:)b", r"(?i:(?s:.))", r"(?i)ß", r"ſ", r"(?i)s+", r"\bhttp\b", r"\Bx", r"\w+\b", r"\b\w+", r"(?a)\b\w+", r"[a-z]{3}", r"[a-z]{3,}$", r"x{0}", r"x{0,0}y", r"(?x) # only a comment",
    r"(?x)[ ]", r"(?x)\ ", r"(?x:a b)c d", r"a\ b", r"\.", r"\-", r"\/", r"\_", r"\é", r"[\é]", r"[\.]", r"[.]", r"\Z", r"x\Z", r"\A.", r"[\u00e9\x41\101]", r"[\x4]", r"[\u00]", r"(?#)", r"a{1,2}?", r"a{1,2}+",
    r"\d+(?:\.\d+)?", r"(?:\d+\.){3}\d+", r"^https?://", r"^(https?)://([^/]+)(/.*)?$", r"\.m3u8?(\?.*)?$", r"(?i)\.(mp4|mkv)$", r"[?&]token=[^&]*", r"/+", r"//+", r"(?<=/)x", r"a(?=b)",
    r"\p{L}", r"\X", r"\h", r"\R", r"\K", r"[[:alpha:]]", r"[[a]]", r"a{2,3}{4}", r"(?i)(?i)a", r"x(?i)", r"(?i)x(?-i)", r"[\[]", r"[\]]", r"[a-a]", r"[a-b-c]", r"[a--]", r"[--a]", r"[!--]",
]
for p in CURATED:
    for rep in [""]:
        add("verdict", p, rep, True)
# random patterns
ATOMS = ["a", "b", "x", ".", r"\.", "/", r"\d", r"\w", r"\s", r"\D", r"\W", r"\S", "[a-z]", "[^/]", "[0-9a-f]", r"[^\d]", "é", r"\x41", r"\u00e9", "-", "_", ":", "=", r"\?", "[.]", r"[\w-]", "[a-]", "[]a]",
         r"\/", " ", "ß", "K", "日", "[é-ü]", "[^é]", r"[\W]", r"[^\W]", r"[\S\d]", "[a-cx-z]"]
QUANTS = ["", "", "", "", "*", "+", "?", "{2}", "{1,3}", "{2,}", "*?", "+?", "??", "{,3}", "*+", "++", "{0}", "{3,1}", "{1,100}", "{5000}", "{,}"]
SPEC = ["^", "$", r"\b", r"\B", r"\A", r"\Z"]
OPENS = ["(", "(?:", "(?P<n1>", "(?i:", "(?s:", "(?-i:", "(?m:", "(?x:", "(?a:", "(?=", "(?!", "(?<=", "(?>", "(?P<n2>"]
def gen(depth):
    n = random.randint(1, 4)
    parts = []
    for _ in range(n):
        r = random.random()
        if r < .6 or depth > 2:
            parts.append(random.choice(ATOMS) + random.choice(QUANTS))
        elif r < .8:
            parts.append(random.choice(OPENS) + gen(depth + 1) + ")" + random.choice(QUANTS))
        elif r < .9:
            parts.append(random.choice(SPEC))
        else:
            parts.append(gen(depth + 1) + "|" + gen(depth + 1))
    return "".join(parts)
def mutate(s):
    if not s: return s
    i = random.randrange(len(s)); k = random.random()
    junk = random.choice("()[]{}*+?\\|^$.-,:<>=!#P")
    if k < .33: return s[:i] + s[i + 1:]
    if k < .66: return s[:i] + junk + s[i:]
    return s[:i] + junk + s[i + 1:]
PATS = []
for _ in range(3000):
    p = gen(0)
    if random.random() < .12: p = random.choice(["(?i)", "(?s)", "(?m)", "(?x)", "(?a)", "(?is)"]) + p
    if random.random() < .15: p = mutate(p)
    PATS.append(p)
for p in PATS:
    add("verdict", p, random.choice(REPL) if random.random() < .3 else "", True)
for p in CURATED[:40] + CURATED[100:160]:
    for rep in random.sample(REPL, 8):
        add("verdict", p, rep, True)
add("verdict", "", "", True); add("verdict", "", "", False); add("verdict", "a", "", False); add("verdict", "(", "\\", False)
add("verdict", "a" * 300, "", True); add("verdict", "a" * 301, "", True); add("verdict", "a", "b" * 2000, True); add("verdict", "a", "b" * 2001, True)
add("verdict", "(" * 100 + ")" * 100, "", True); add("verdict", "(?:" * 120 + "a" + ")" * 120, "", True); add("verdict", "(" * 250 + "a" + ")" * 250, "", True)
# apply
for p in GOOD + CURATED[:60]:
    for u in random.sample(URLS, 8):
        for rep in random.sample(REPL, 2) + [""]:
            add("apply", u, [{"find": p, "replace": rep, "regex": True}])
for p in PATS[:1200]:
    u = random.choice(URLS)
    add("apply", u, [{"find": p, "replace": random.choice(REPL), "regex": True}])
for _ in range(400):
    rules = []
    for _k in range(random.randint(1, 4)):
        if random.random() < .4: rules.append({"find": random.choice(["http://", "/live/", "a", ".ts", "x", "é", "//", "."]), "replace": random.choice(["", "https://", "/", "ZZ", "é", "a" * 3000]), "regex": False})
        else: rules.append({"find": random.choice(GOOD), "replace": random.choice(REPL), "regex": True})
    add("apply", random.choice(URLS), rules)

# simpler, URL-shaped patterns: most of them are accepted, so what they do to an address is compared too
random.seed(1234)
FATOMS = ["http", "://", "live", r"\.ts", "example", "a", "x", ".", r"\.", "/", r"\d", r"\w", r"\s", r"\W", r"\D", r"[a-z]", r"[^/]", r"[0-9]", "é", "-", "=", r"\?", "&", ":", "K", "ß", "s", r"[^\d]", r"[\w.]", r"[a-f0-9]", "日", " ", "\n"]
FQ = ["", "", "", "*", "+", "?", "{2}", "{1,3}", "{2,}", "*?", "+?", "??", "{,3}", "*+", "++"]
def simple():
    parts = []
    for _ in range(random.randint(1, 4)):
        r = random.random()
        a = random.choice(FATOMS)
        if r < .72: parts.append(a + random.choice(FQ))
        elif r < .8: parts.append(random.choice(["^", "$", r"\b", r"\B", r"\A", r"\Z"]))
        elif r < .9: parts.append(random.choice(["(", "(?:", "(?P<n1>"]) + random.choice(FATOMS) + random.choice(FATOMS) + ")")
        else: parts.append(random.choice(["(?:", "("]) + "|".join(random.choice(["http", "https", "ts", "mkv", "a", "b", "live", "x", "é"]) for _ in range(random.randint(2, 3))) + ")")
    p = "".join(parts)
    if random.random() < .15: p = random.choice(["(?i)", "(?s)", "(?m)", "(?a)", "(?x)"]) + p
    return p
SIMPLE = [simple() for _ in range(4000)]
URL2 = [u for u in URLS if len(u) < 700]
for p in SIMPLE:
    rep = random.choice(["", "", "X", "\\1", "\\g<1>", "\\g<n1>", "[\\0]", "-"])
    add("verdict", p, rep, True)
    for u in random.sample(URL2, 3):
        add("apply", u, [{"find": p, "replace": rep, "regex": True}])
# a rule that would make the address too long, and text rules in general
add("apply", "a" * 9000, [{"find": "a", "replace": "bb", "regex": False}])
add("apply", "a" * 3000, [{"find": "a", "replace": "bbbbbbbbbbbb", "regex": False}])
add("apply", "http://x/", [{"find": "http://x/", "replace": "", "regex": False}])
add("apply", "http://x/", [{"find": "http://x/", "replace": "  ", "regex": False}])
add("apply", "abab", [{"find": "ab", "replace": "", "regex": False}, {"find": "q", "replace": "z", "regex": False}])
add("apply", "aaaa", [{"find": "aa", "replace": "a", "regex": False}])
add("apply", "", [{"find": "a", "replace": "b", "regex": False}])
add("apply", "abc", [])
# parse / dump
for v in ["", "  ", "[]", "[{\"find\": \"a\", \"replace\": \"b\"}]", "[{\"find\": \"a\"}, {\"find\": \"\"}, 5, {\"replace\": \"x\"}, {\"find\": 3}, {\"find\": \"é\", \"replace\": 7, \"regex\": 1}]",
          "not json", "{}", "null", "[{\"find\": \"a\", \"regex\": \"false\"}, {\"find\": \"b\", \"regex\": 0}, {\"find\": \"c\", \"regex\": []}, {\"find\": \"d\", \"regex\": \"\"}]",
          json.dumps([{"find": "f%d" % i, "replace": "r"} for i in range(30)]), [{"find": "a", "replace": "b", "regex": True}], [], "{\"find\": \"a\"}", 5, None,
          "[{\"find\": \"a\", \"find\": \"b\"}]", "[{\"find\": \"x\\u00e9\\ud83d\\ude00\", \"replace\": \"\\n\"}]"]:
    add("parse", v)
add("dump", [])
add("dump", [{"find": "a", "replace": "b", "regex": False}, {"find": "é", "replace": "\"q\"\n", "regex": True}, {"find": "x", "replace": "", "regex": True}])
json.dump(C, open("rewrite_cases.json", "w"), ensure_ascii=False)
print(len(C), "cases")
