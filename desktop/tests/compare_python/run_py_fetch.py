import base64, json, os, shutil, sys, threading, time, types
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
import backend as B
cases = json.load(open(sys.argv[1]))
def wait(cond, secs=5.0):
    t = time.time()
    while not cond():
        if time.time() - t > secs: return False
        time.sleep(0.002)
    return True
class Resp:
    def __init__(s, status, body): s.status_code = status; s.body = body
    pos = 0
    def iter_content(s, n):
        while s.pos < len(s.body):          # a second call carries on where the first stopped, as a streamed reply does
            chunk = s.body[s.pos:s.pos + n]; s.pos += len(chunk)
            yield chunk
    def close(s): pass
out = []
for n, c in enumerate(cases):
    t = c["t"]
    if t == "queue":
        started, done = [], []
        sem = threading.Semaphore(0)
        fail = set(c["fail"])
        def fn(sid):
            started.append(sid); sem.acquire()
            if sid in fail: raise RuntimeError("boom")
            return {"v": sid}
        f = B.EpgFetcher(fn, lambda sid, info: done.append([sid, info]), 1)
        def settle():
            wait(lambda: len(done) >= len(started) - (1 if len(f._q) else 0) and (len(f._q) == 0 or len(started) == len(done) + 1))
        f.request(-1); wait(lambda: len(started) == 1)
        for op in c["ops"]:
            if op[0] == "req":
                idle = len(started) == len(done); f.request(op[1])
                if idle: wait(lambda: len(started) == len(done) + 1)
            elif len(started) > len(done):
                k = len(done); sem.release(); wait(lambda: len(done) == k + 1); wait(lambda: len(f._q) == 0 or len(started) == len(done) + 1)
        while len(started) > len(done):
            k = len(done); sem.release(); wait(lambda: len(done) == k + 1); wait(lambda: len(f._q) == 0 or len(started) == len(done) + 1)
        f.close()
        out.append({"started": started, "done": done})
    elif t == "art":
        d = "/tmp/cc_art_py/s%d" % n; shutil.rmtree(d, ignore_errors=True)
        fetched, done, logs, res = [], [], [], []
        def fetch(url):
            fetched.append(url)
            if url.endswith("bad.jpg"): raise RuntimeError("boom")
            if url.endswith("val.jpg"): raise ValueError("not a usable image")
            if url.endswith("empty.jpg"): return b""
            return b"IMG" + url.encode()[-20:]
        f = B.ArtCache(d, lambda u, k, p: done.append([u, k, os.path.basename(p)]), 1, fetch, logs.append)
        for op in c["ops"]:
            if op[0] == "req":
                f.request(op[1], op[2]); wait(lambda: not f._fetcher._pending); time.sleep(0.03)
            else: res.append(os.path.basename(f.local(op[1], op[2])))
        f.close()
        files = sorted([x, os.path.getsize(os.path.join(d, x))] for x in os.listdir(d)) if os.path.isdir(d) else []
        out.append({"fetched": fetched, "done": done, "log": logs, "local": res, "files": files})
    else:
        body = base64.b64decode(c["body"])
        def get(url, stream=False, timeout=None):
            if c["fail"]:
                raise type(c["fail"], (Exception,), {})("x")
            return Resp(c["status"], body)
        out.append(list(B.check_guide_link("http://x.example/g.xml", get)))
print(json.dumps(out))
