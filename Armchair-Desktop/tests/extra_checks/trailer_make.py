import sys, json, random, importlib.util, re
sys.path.insert(0,'/home/claude/armchair-linux')
# pull the two static methods out of armchair.py without importing PyQt
src = open('/home/claude/armchair-linux/armchair.py').read()
def grab(name):
    m = re.search(r"    @staticmethod\n    def %s\(.*?(?=\n    @|\n    def )" % name, src, re.S)
    import textwrap
    code = textwrap.dedent(m.group(0).replace("    @staticmethod\n","",1))
    code = code.replace("(text: str, login: str)", "(text, login)").replace("def %s(self" % name, "def %s(" % name)
    return code
ns = {"json": json}
exec(grab("_trailer_reason"), ns); exec(grab("_trailer_streams"), ns)
reason, streams = ns["_trailer_reason"], ns["_trailer_streams"]
random.seed(2)
texts = ["ERROR: [youtube] abc: Sign in to confirm you're not a bot", "ERROR: could not find firefox cookies database", "HTTP Error 403: Forbidden", "ERROR: Unsupported URL: x", "ERROR: Video unavailable", "ERROR: unable to download webpage: Temporary failure in name resolution", "weird\nlast line here ERROR: boom\n\n", "", "   \n  ", "ERROR: " + "é"*200, "There is no video here", "line1\r\nERROR: something odd\r\n"]
cases=[]
for t in texts:
    for login in ("", "Firefox", "the cookies file"):
        cases.append({"t":"r","text":t,"login":login,"py":reason(t,login)})
ok = {"requested_formats":[{"url":"https://v/1","http_headers":{"A":"b"}},{"url":"https://a/2","http_headers":{"C":"d"}}],"http_headers":{"Z":"z"}}
sin = {"url":"https://x/y","http_headers":{"UA":"q"}}
srch = {"entries":[ok]}
for d in (ok, sin, srch, {"entries":[]}, {"entries":[sin]}, {"url":"ftp://x"}, {"requested_formats":[{"url":"https://a"},{"x":1}]}, {"requested_formats":[{"url":"https://a"},{"url":"https://b"},{"url":"https://c"}]}, [1], {"requested_formats":[{"url":"https://a"}],"http_headers":{"K":"v"}}):
    t = json.dumps(d); cases.append({"t":"s","text":t,"py":streams(t)})
cases.append({"t":"s","text":"not json","py":streams("not json")})
json.dump(cases,open('tt.json','w'))
