import json, sys
sys.path.insert(0, "__WORK__")
from dopeiptv.providers import boxes as B, enigma2 as E, tvheadend as T, hdhomerun as H
cases = json.load(open(sys.argv[1]))
def norm(v):
    if isinstance(v, bytes): return v.decode("utf-8", "replace")
    if isinstance(v, tuple): return [norm(x) for x in v]
    if isinstance(v, (list, set)): return [norm(x) for x in v]
    if isinstance(v, dict): return {k: norm(x) for k, x in v.items()}
    return v
def rows_of(c): return c._rows
out = []
for c in cases:
    fn, a = c["fn"], c["args"]
    try:
        if fn == "clean_text": r = B.clean_text(*a)
        elif fn == "stable_ids":
            taken = set(); r = [B.stable_id(k, taken) for k in a[0]]
        elif fn in ("normalize_server", "with_login", "xmltv_time"): r = getattr(B, fn)(*a)
        elif fn == "number": r = B._number(*a)
        elif fn == "day": r = B._day(*a)
        elif fn == "build_xmltv": r = B.build_xmltv([tuple(x) for x in a[0]], a[1])
        elif fn == "take":
            cl = B.BoxClient("x"); cl._take(*a)
            r = {"rows": cl._rows, "by_id": [cl._by_id[k] for k in cl._by_id], "recs": cl._recs}
        elif fn == "guide":
            cl = B.BoxClient("x"); cl._take(a[0], []); r = cl.guide_channels()
        elif fn in ("ref_fields", "ref_flags", "is_marker", "is_bouquet", "iptv_address", "ref_key", "picon_name"): r = getattr(E, fn)(*a)
        elif fn == "e2_length": r = E._length(*a)
        elif fn == "e2_int": r = E._int(*a)
        elif fn == "tvh_num": r = T._num(*a)
        elif fn in ("e2_stream_url", "e2_icon", "e2_channel_rows", "e2_recording"):
            cl = E.Enigma2Client(a[0], a[1], a[2], a[3])
            if fn == "e2_stream_url": r = cl._stream_url(a[4])
            elif fn == "e2_icon":
                cl.box_info = {"openwebif": a[4]}; r = cl._icon(a[5])
            elif fn == "e2_channel_rows":
                cl.box_info = {"openwebif": a[4]}
                def services(sref, tree=a[6 + 1]):
                    v = tree[sref]
                    if v == "raise": raise RuntimeError("x")
                    return [tuple(x) for x in v]
                cl._services = services; out_rows = []
                cl._channel_rows([tuple(x) for x in a[5]], a[6], 1, out_rows, "")
                r = out_rows
            else:
                class El:
                    def __init__(s, t): s.text = t
                class M:
                    def __init__(s, d): s.d = d
                    def find(s, tag): return El(s.d[tag]) if tag in s.d else None
                class Root:
                    def iter(s, tag): return [M(a[4])]
                cl.get_xml = lambda *x, **k: Root()
                r = cl._recordings()
                r = r[0] if r else None
        elif fn == "tvh_rows":
            cl = T.TvheadendClient(a[0], a[1], a[2], a[3])
            def entries(path, extra=None, tags=a[4], chs=a[5]): return tags if "channeltag" in path else [dict(c) for c in chs]
            cl._entries = entries; cl._recordings = lambda: []
            r = cl._load()[0]
        elif fn == "tvh_recordings":
            cl = T.TvheadendClient(a[0], a[1], a[2], {}); cl._entries = lambda *x, **k: [dict(c) for c in a[3]]
            r = cl._recordings()
        elif fn == "hdhr_major": r = H._major(*a)
        elif fn == "hdhr_rows":
            cl = H.HDHomeRunClient(a[0], a[1], a[2], a[3]); cl.get_json = lambda *x, **k: a[4]
            r = cl._load()[0]
        elif fn == "hdhr_packet": r = list(H.discover_packet())
        elif fn == "hdhr_reply":
            r = H.parse_reply(bytes(a[0]), a[1])
        else: raise KeyError(fn)
        out.append({"ok": norm(r)})
    except Exception as e:
        out.append({"err": type(e).__name__})
print(json.dumps(out))
