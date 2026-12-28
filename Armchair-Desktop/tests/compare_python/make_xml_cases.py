"""Bytes for parse_xml: well-formed documents of every shape the boxes send, and the same torn, mangled and mis-declared."""
import json, os, random
R = random.Random(int(os.environ.get("SEED", "3")))
N = int(os.environ.get("CASES", "3000"))
TAGS = ["a", "e2about", "e2service", "x:y", "ns:t", "t-1", "_u", "é", "日本"]
TEXTS = ["hi", "a &amp; b", "&lt;&gt;&quot;&apos;", "&#65;&#x42;", "&nbsp;", "&#0;", "&#x1F600;", "<![CDATA[raw <b> &]]>", "line1\r\nline2\rx", "tab\there", "\x86News\x87", "ü", "]]>", "a]b", "&amp", "& x", "", " ", "\n  ", "<!-- c -->t", "<?pi x?>t", "None"]
SAFE_TAGS = ["a", "e2about", "e2service", "t-1", "_u", "é", "日本"]
SAFE_TEXTS = ["hi", "a &amp; b", "&lt;&gt;&quot;&apos;", "&#65;&#x42;", "&#x1F600;", "<![CDATA[raw <b> &]]>", "line1\r\nline2\rx", "tab\there", "\x86News\x87", "ü", "a]b", "", " ", "\n  ", "<!-- c -->t", "<?pi x?>t", "None"]
def el(depth=0):
    t = R.choice(TAGS if R.random() < .1 else SAFE_TAGS)
    attrs = "".join(' %s=%s' % (R.choice(["id", "a", "xmlns", "xmlns:ns", "xmlns:x", "xml:lang", "b-c"]), R.choice(['"1"', "'v'", '"a&amp;b"', '"v"', '"u"', '"a\nb"'] + (['"<"', '""', "1"] if R.random() < .1 else [])))  for _ in range(R.choice([0, 0, 0, 1, 2])))
    if R.random() < .15: return "<%s%s/>" % (t, attrs)
    body = (R.choice(TEXTS) if R.random() < .1 else R.choice(SAFE_TEXTS)) if R.random() < .6 else ""
    if depth < 3:
        for _ in range(R.choice([0, 0, 1, 2, 3])): body += el(depth + 1) + R.choice(["", "tail", " "])
    return "<%s%s>%s</%s>" % (t, attrs, body, t)
def doc():
    d = el()
    pre = R.choice(["", "", '<?xml version="1.0"?>', '<?xml version="1.0" encoding="UTF-8"?>', '<?xml version="1.0" encoding="ISO-8859-1"?>', '<?xml version="1.0" encoding="windows-1252"?>', "<?xml version='1.0' encoding='ascii'?>",
                    '<?xml version="1.0" encoding="bogus-enc"?>', '<?xml encoding="a" version="1.0" encoding="UTF-8"?>', "\ufeff", "\ufeff<?xml version=\"1.0\"?>", "  \n<?xml version=\"1.0\"?>",
                    "<!DOCTYPE a>", "<!DOCTYPE a [<!ENTITY e 'v'>]>", "<!doctype a SYSTEM 'x'>", "<!-- c -->", "<?pi?>", "<?xml version=\"1.0\"?><!DOCTYPE a [ <!ENTITY e 'v'> ]>\n"])
    post = R.choice(["", "", "\n", "<!-- end -->", "junk", "<b/>", "<?pi?>", "  "])
    return pre + d + post
def mutate(s):
    for _ in range(R.choice([0, 0, 0, 0, 0, 0, 1, 2])):
        if not s: break
        k = R.random(); i = R.randrange(len(s))
        if k < .25: s = s[:i]
        elif k < .45: s = s[:i] + R.choice(["<", ">", "&", "\x00", "\x1b", "\ufffe", "</", "]]>", "--", '"', "\x85", "\x9f"]) + s[i:]
        elif k < .6: s = s[:i] + s[i + 1:]
        elif k < .8: s = s.replace("</", "</z", 1)
        else: s = s[:i] + s[i:].replace(">", "", 1)
    return s
cases = []
for _ in range(N):
    s = mutate(doc())
    enc = R.choice(["utf-8", "utf-8", "utf-8", "latin-1", "cp1252"])
    try: b = s.encode(enc)
    except UnicodeEncodeError: b = s.encode("utf-8")
    if R.random() < .05: b = b + bytes([R.randrange(128, 256)])
    cases.append(b.hex())
json.dump(cases, open("xml_cases.json", "w"))
print(len(cases), "scenarios")
