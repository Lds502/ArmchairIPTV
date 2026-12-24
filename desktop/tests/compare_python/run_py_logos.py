import json, os, shutil, sys, tempfile
sys.path.insert(0, "__BACKEND__")
import logos as L
cases = json.load(open(sys.argv[1]))
tick = [1700000000]
def touch_dirs(root):
    tick[0] += 10
    for r, ds, fs in os.walk(root):
        os.utime(r, (tick[0], tick[0]))
def make(root, spec):
    d, name = spec.split("|", 1)
    p = os.path.join(root, d) if d else root
    os.makedirs(p, exist_ok=True)
    open(os.path.join(p, name), "w").write("x")
out = []
for c in cases:
    res = []
    tick[0] = 1700000000
    root = tempfile.mkdtemp()
    home = os.path.join(root, "HOME"); os.makedirs(os.path.join(home, "pics"), exist_ok=True); os.environ["HOME"] = home
    lib = os.path.join(root, "lib"); os.makedirs(lib)
    try:
        for f in c["files"]: make(lib, f)
        touch_dirs(lib)
        lf = L.LogoFolder(); lf.configure(lib, c["fuzzy"], c["first"])
        added = []
        def rel(p): return p.replace(root, "<R>") if isinstance(p, str) else p
        for op in c["ops"]:
            k = op[0]
            try:
                if k == "find": r = rel(lf.find(op[1]))
                elif k == "pick": r = rel(lf.pick(op[1], op[2]))
                elif k == "configure": lf.configure({"": "", "a": lib + "/", "~": "~", "~/pics": "~/pics", " a ": "  " + lib + "  "}.get(op[1], op[1]), op[2], op[3]); r = rel(lf.folder)
                elif k == "add": make(lib, op[1]); added.append(op[1]); touch_dirs(lib); r = None
                elif k == "remove":
                    left = sorted(os.path.join(rr, f) for rr, ds, fs in os.walk(lib) for f in fs)
                    if left: os.remove(left[0])
                    touch_dirs(lib); r = None
                elif k == "active": r = lf.active
                res.append({"ok": r})
            except Exception as e:
                res.append({"err": type(e).__name__})
    finally:
        shutil.rmtree(root, ignore_errors=True)
    out.append(res)
print(json.dumps(out))
