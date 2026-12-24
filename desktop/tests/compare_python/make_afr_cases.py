import json, random, sys
sys.path.insert(0, '__BACKEND__')
import afr
random.seed(5)
def norm(outs):
    return [{"name": o["name"], "mode": o["mode"], "w": o["w"], "h": o["h"], "hz": o["hz"], "modes": [[m["id"], m["w"], m["h"], m["hz"]] for m in o["modes"]]} for o in outs]
cases = []
RATES = [23.976, 24.0, 25.0, 29.97, 30.0, 48.0, 50.0, 59.94, 60.0, 72.0, 75.0, 100.0, 119.88, 120.0, 144.0]
SIZES = [(1920,1080),(3840,2160),(1280,720),(2560,1440)]
def rnd_modes():
    ms = []; i = 0
    for (w,h) in random.sample(SIZES, random.randint(1,3)):
        for r in random.sample(RATES, random.randint(1,7)):
            ms.append({"id": str(i), "size": {"width": w, "height": h}, "refreshRate": r}); i += 1
    return ms
for n in range(150):
    outs = []
    for k in range(random.randint(1,3)):
        ms = rnd_modes()
        o = {"name": random.choice(["HDMI-A-1","DP-2","eDP-1"])+str(k), "enabled": random.random()<0.9, "connected": random.random()<0.95,
             "modes": ms, "currentModeId": random.choice(ms)["id"] if random.random()<0.9 else "zz"}
        if random.random()<0.8: o["priority"] = random.randint(1,3)
        outs.append(o)
    text = json.dumps({"outputs": outs})
    cases.append({"t": "kscreen", "text": text, "py": norm(afr.parse_outputs(text))})
    # pick mode on each parsed output
    for o in afr.parse_outputs(text)[:1]:
        for fps in [23.976, 24, 25, 29.97, 30, 50, 59.94, 60, 9, 131, 47.9]:
            cases.append({"t": "pick", "text": text, "fps": fps, "py": afr.pick_mode(o, fps)})
# xrandr
for n in range(40):
    lines = []
    for k in range(random.randint(1,3)):
        conn = random.choice(["connected","connected primary","disconnected"])
        w,h = random.choice(SIZES)
        if conn.startswith("connected"):
            lines.append(f"HDMI-{k} {conn} {w}x{h}+0+0 (normal left inverted right x axis y axis) 600mm x 340mm" if random.random()<0.85 else f"HDMI-{k} {conn} (normal left inverted right x axis y axis)")
        else: lines.append(f"DP-{k} disconnected (normal left inverted right x axis y axis)")
        for (mw,mh) in random.sample(SIZES, 2):
            rs = random.sample(RATES, random.randint(1,5)); cur = random.choice(rs)
            lines.append(f"   {mw}x{mh}{random.choice(['','','i'])}     " + "  ".join(f"{r:.2f}" + ("*" if r==cur else "") + ("+" if random.random()<.3 else "") for r in rs))
    text = "Screen 0: minimum 8 x 8\n" + "\n".join(lines) + "\n"
    cases.append({"t": "xrandr", "text": text, "py": norm(afr.parse_xrandr(text))})
# wlr
for n in range(40):
    lines = []
    for k in range(random.randint(1,3)):
        lines.append(f"HDMI-A-{k} \"Some Monitor (HDMI-A-{k})\"")
        lines.append("  Make: X"); lines.append("  Enabled: " + random.choice(["yes","yes","no"])); lines.append("  Modes:")
        rs = random.sample(RATES, random.randint(1,4)); cur = random.choice(rs)
        for r in rs:
            w,h = random.choice(SIZES)
            tags = []
            if r==cur: tags.append("current")
            if random.random()<.3: tags.append("preferred")
            lines.append(f"    {w}x{h} px, {r:.6f} Hz" + (f" ({', '.join(tags)})" if tags else ""))
    text = "\n".join(lines) + "\n"
    cases.append({"t": "wlr", "text": text, "py": norm(afr.parse_wlr_randr(text))})
# hypr
for n in range(40):
    mons = []
    for k in range(random.randint(1,3)):
        w,h = random.choice(SIZES); rs = random.sample(RATES, random.randint(1,5))
        am = [f"{w}x{h}@{r:.2f}Hz" for r in rs] + [f"{random.choice(SIZES)[0]}x600@60.00Hz"]
        mons.append({"name": f"DP-{k}", "width": w, "height": h, "refreshRate": random.choice(rs)+random.choice([0,0,0.001,0.7]), "availableModes": am, "x": k*1920, "y": 0, "scale": random.choice([1,1.25,2]), "disabled": random.random()<0.1})
    text = json.dumps(mons)
    outs = afr.parse_hyprland(text)
    cases.append({"t": "hypr", "text": text, "py": [dict(o_, x=o["x"], y=o["y"], scale=o["scale"]) for o, o_ in zip(outs, norm(outs))]})
# mutter
def gv_mon(name, modes, cur):
    ms = []
    for (mid,w,h,hz) in modes:
        props = "{'is-current': <true>}" if mid==cur else "{}"
        ms.append(f"('{mid}', {w}, {h}, {hz}, 1.0, [1.0, 2.0], {props})")
    return f"(('{name}', 'AUO', 'Panel', '0x00'), [{', '.join(ms)}], {{'display-name': <'Built-in'>}})"
for n in range(40):
    names = [f"HDMI-{k}" for k in range(random.randint(1,3))]
    monitors = []; logical = []; x = 0
    for k, nm in enumerate(names):
        w,h = random.choice(SIZES)
        modes = []
        for r in random.sample(RATES, random.randint(1,5)):
            modes.append((f"{w}x{h}@{r:.3f}", w, h, f"{r:.6f}"))
        cur = random.choice(modes)[0]
        monitors.append(gv_mon(nm, modes, cur))
        logical.append(f"({x}, 0, {random.choice(['1.0','2.0','1.25'])}, uint32 {random.choice([0,1])}, {'true' if k==0 else 'false'}, [('{nm}', 'AUO', 'Panel', '0x00')], {{}})")
        x += w
    text = f"(uint32 {random.randint(1,9)}, [{', '.join(monitors)}], [{', '.join(logical)}], {{'layout-mode': <uint32 1>, 'renderer': <@s 'x'>}})"
    st = afr.parse_mutter(text)
    cases.append({"t": "mutter", "text": text, "py": norm(st["outputs"]) if st else None, "serial": st["serial"] if st else None})
# FrameRate
class R:
    def __init__(s, rc, out): s.returncode, s.stdout = rc, out
for n in range(60):
    kind = random.choice(["kscreen","xrandr","wlr"])
    env = {"kscreen": {"XDG_CURRENT_DESKTOP":"KDE","XDG_SESSION_TYPE":"wayland"}, "xrandr": {"XDG_CURRENT_DESKTOP":"XFCE","XDG_SESSION_TYPE":"x11"}, "wlr": {"XDG_CURRENT_DESKTOP":"sway","XDG_SESSION_TYPE":"wayland"}}[kind]
    # use a case text from above of that kind
    pool = [c for c in cases if c["t"] == {"kscreen":"kscreen","xrandr":"xrandr","wlr":"wlr"}[kind] and c["py"]]
    c = random.choice(pool)
    fpss = [random.choice([24,25,30,50,60,23.976]) for _ in range(random.randint(1,4))]
    rcs = [random.choice([0,0,0,1]) for _ in range(12)]; rcs0 = list(rcs)
    calls = []; saved = []
    def run(cmd, capture_output=True, text=True, timeout=8, _c=c, _rcs=rcs):
        calls.append(cmd)
        if cmd[0] in ("kscreen-doctor",) and cmd[1] == "-j": return R(0, _c["text"])
        if cmd[0] in ("xrandr",) and cmd[1] == "--query": return R(0, _c["text"])
        if cmd[0] == "wlr-randr" and len(cmd) == 1: return R(0, _c["text"])
        return R(_rcs.pop(0) if _rcs else 0, "")
    fr = afr.FrameRate(run=run, which=lambda t: True, save=lambda v: saved.append(v), env=env)
    msgs = [fr.apply(f) for f in fpss] + [fr.restore()]
    cases.append({"t": "frame", "kind": kind, "text": c["text"], "fps": fpss, "rcs": rcs0, "py": {"msgs": msgs, "calls": calls, "saved": saved, "undo": fr.undo and list(fr.undo)}})
# choose
envs = [{"XDG_CURRENT_DESKTOP":"KDE","XDG_SESSION_TYPE":"wayland"},{"XDG_CURRENT_DESKTOP":"GNOME","XDG_SESSION_TYPE":"wayland"},{"XDG_CURRENT_DESKTOP":"GNOME","XDG_SESSION_TYPE":"x11"},{"XDG_CURRENT_DESKTOP":"COSMIC","XDG_SESSION_TYPE":"wayland"},{"XDG_CURRENT_DESKTOP":"sway","WAYLAND_DISPLAY":"w"},{"HYPRLAND_INSTANCE_SIGNATURE":"x","XDG_SESSION_TYPE":"wayland"},{},{"DISPLAY":":0"},{"XDG_CURRENT_DESKTOP":"ubuntu:GNOME","XDG_SESSION_TYPE":"wayland"}]
for e in envs:
    for have in (True, False):
        fr = afr.FrameRate(run=None, which=lambda t, h=have: h, env=e)
        cases.append({"t": "choose", "env": e, "have": have, "py": {"label": fr.label, "reason": fr.reason, "ok": fr.available()}})
json.dump(cases, open('__WORK__/afr_cases.json','w'))
print(len(cases))
# mutter set commands
class R2:
    def __init__(s, rc, out): s.returncode, s.stdout = rc, out
cases = json.load(open('__WORK__/afr_cases.json'))
extra = []
for c in [c for c in cases if c["t"] == "mutter" and c["py"]][:30]:
    calls = []
    def run(cmd, capture_output=True, text=True, timeout=8, _t=c["text"]):
        calls.append(cmd)
        return R2(0, _t if "GetCurrentState" in cmd[-1] else "")
    m = afr.Mutter(run, lambda t: True)
    o = m.outputs()[0]; calls.clear()
    ok = m.set(o["name"], o["modes"][-1]["id"])
    extra.append({"t": "mutterset", "text": c["text"], "name": o["name"], "mode": o["modes"][-1]["id"], "py": {"ok": ok, "calls": calls}})
cases += extra
json.dump(cases, open('__WORK__/afr_cases.json','w')); print(len(cases))
