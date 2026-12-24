import json, sys, os
sys.path.insert(0, "__WORK__")
from dopeiptv.core import hls_cap as H, channel_numbers as N, nerd as NE, nerd_lists as NL
cases = json.load(open(sys.argv[1]))
class Store:
    def __init__(self, d=None): self.d = dict(d or {})
    def value(self, k, default=None): return self.d.get(k, default)
    def setValue(self, k, v): self.d[k] = v
def cap(d): return H.Cap(height=d.get("height", 0), bits=d.get("bits", 0), lowest=d.get("lowest", False))
def norm(v):
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, (list, set)): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    if isinstance(v, H.Cap): return {"height": v.height, "bits": v.bits, "lowest": v.lowest}
    return v
def use(settings):
    NE.install(Store(settings)); return NE.current()
out = []
for c in cases:
    fn, a = c["fn"], c["args"]
    try:
        if fn == "cap_of": r = H.cap_of(*a)
        elif fn == "hls_options": r = H.mpv_options(cap(a[0]), a[1])
        elif fn == "describe": r = H.describe(cap(a[0]))
        elif fn == "pick": r = H.pick(a[0], cap(a[1]))
        elif fn == "chno_valid": r = N.valid(a[0])
        elif fn == "chno_seq":
            st = Store(); res = []
            for op in a[0]:
                if op[0] == "raw":
                    st.d[N.key(op[1])] = op[2]; N._parsed.pop(op[1], None); N._applied.discard(op[1]); res.append(None)
                elif op[0] == "set": res.append(N.set_number(st, op[1], op[2], op[3]))
                elif op[0] == "clear_all": res.append(N.clear_all(st, op[1]))
                elif op[0] == "number_all": res.append(N.number_all(st, op[1], op[2], op[3]))
                elif op[0] == "find":
                    nums = N.stored(st, op[1]); f = N.find(op[2], op[3], nums); res.append(None if f is None else op[2].index(f))
                else:
                    nums = N.stored(st, op[1]); rows = [dict(x) for x in op[2]]
                    sh = [N.shown(x, nums) for x in rows]; ap = N.apply([dict(x) for x in rows], op[1], nums)
                    res.append({"shown": sh, "applied": ap})
                res.append(dict(st.d))
            r = res
        elif fn == "parse_mpv_options": r = NE.parse_mpv_options(a[0])
        elif fn == "parse_headers": r = NE.parse_headers(a[0])
        elif fn == "parse_ifconfig": r = NE.parse_ifconfig(a[0])
        elif fn == "parse_ipconfig": r = NE.parse_ipconfig(a[0])
        elif fn == "is_home_host": r = NE.is_home_host(a[0])
        elif fn == "is_own_file": r = NE.is_own_file(a[0])
        elif fn == "is_lan_url": r = NE.is_lan_url(a[0])
        elif fn == "is_local_stream": r = NE.is_local_stream(a[0], a[1])
        elif fn == "is_loopback": r = NE._is_loopback(a[0])
        elif fn == "profile":
            n = use(a[0]); src = a[1]; r = {"ua": n.user_agent(src), "headers": n.headers(src), "proxy": n.proxy(src, a[2]), "stream": n.stream_options(src, a[2]), "cap": n.hls_cap()}
        elif fn == "core_options": r = use(a[0]).core_options(a[1])
        elif fn == "vpn": r = use(a[0]).vpn_blocks(a[1])
        elif fn == "blocks_stream": use(a[0]); r = NE.blocks_stream(a[1], a[2])
        elif fn == "vpn_interfaces": r = NE.vpn_interfaces(a[0])
        elif fn == "snp_name": r = NL.snp_name(a[0])
        elif fn == "picon_names": r = NL._picon_names(a[0])
        elif fn == "picon_index": r = NL.picon_index(a[0])
        elif fn == "decorate":
            use(a[0]); N._applied.clear(); rows = a[2]; r = NL.decorate(rows, None, a[1])
        elif fn == "udpxy": use(a[0]); r = NL.udpxy_url(a[1], a[2])
        elif fn == "set_epg_map":
            res = []
            for init in a[1]:
                st = Store(init); NL.set_epg_map(st, a[0], a[2], a[3]); res.append(st.d)
            r = res
        else: raise KeyError(fn)
        out.append({"ok": norm(r)})
    except Exception as e:
        out.append({"err": type(e).__name__})
print(json.dumps(out))
