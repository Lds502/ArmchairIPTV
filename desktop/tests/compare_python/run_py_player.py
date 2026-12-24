import ast, json, os, re, shutil, subprocess, sys, textwrap, time, types
src = open("__BACKEND__/armchair.py").read()
tree = ast.parse(src)
WANT = {"clean_text", "track_label", "record_name", "make_badges", "choose_player", "_rate", "snap_fps", "stream_info_rows", "external_players", "default_hwdec"}
M = types.SimpleNamespace(IS_WIN=False)
ns = {"re": re, "time": time, "os": os, "shutil": shutil, "subprocess": subprocess, "winport": M, "__name__": "x", "annotations": __import__("__future__").annotations}
ns["VAAPI_DEVICE"] = "/dev/dri/renderD128"
EXT = None; DEC = None
for node in tree.body:
    if isinstance(node, ast.FunctionDef) and node.name in WANT:
        exec(compile(ast.Module([node], []), "armchair.py", "exec"), ns, ns)
    elif isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "EXTERNAL_PLAYERS" for t in node.targets):
        exec(compile(ast.Module([node], []), "armchair.py", "exec"), ns, ns)
# Player.track_options, taken from the class
player = next(n for n in tree.body if isinstance(n, ast.ClassDef) and n.name == "Player")
meth = next(n for n in player.body if isinstance(n, ast.FunctionDef) and n.name == "track_options")
exec(compile(ast.Module([meth], []), "armchair.py", "exec"), ns, ns)
cases = json.load(open(sys.argv[1]))
class Nv:
    def __init__(s, v): s.v = v
    def exists(s): return s.v
def run(c):
    f, a = c[0], c[1:]
    if f == "external_players":
        have = set(a[0]); fp = set(a[1])
        return ns["external_players"](lambda n: n if n in have else None, lambda app: app in fp)
    if f == "default_hwdec":
        choice, env, win, nv, vaapi = a
        M.IS_WIN = win; ns["NVIDIA_DRIVER"] = Nv(nv)
        real_exists = os.path.exists; real_env = dict(os.environ)
        os.environ.pop("ARMCHAIR_HWDEC", None)
        if env is not None: os.environ["ARMCHAIR_HWDEC"] = env
        os.path.exists = lambda p: vaapi if p == "/dev/dri/renderD128" else real_exists(p)
        try: return ns["default_hwdec"](choice)
        finally: os.path.exists = real_exists; os.environ.clear(); os.environ.update(real_env)
    if f == "track_options":
        self = types.SimpleNamespace(_mpv=None if a[0] is None else types.SimpleNamespace(track_list=a[0]))
        return ns["track_options"](self, a[1])
    if f == "record_name": return ns["record_name"](a[0], a[1])
    if f == "snap_fps": return ns["snap_fps"](a[0])
    if f == "make_badges": return ns["make_badges"](*a)
    return ns[f](*a)
out = []
for c in cases:
    try: out.append({"ok": json.loads(json.dumps(run(c)))})
    except Exception as e: out.append({"err": type(e).__name__})
print(json.dumps(out))
