import json, sys, types
sys.path.insert(0, "__WORK__"); sys.path.insert(0, "__BACKEND__")
import PyQt6.QtCore as QC
log = []
class Sig:
    def __init__(s, name): s.name = name
    def emit(s, *a): log.append(s.name + ":" + ",".join(map(str, a)))
class pyqtSignal:
    def __init__(s, *a): pass
    def __set_name__(s, owner, name): s.name = name
    def __get__(s, obj, tp=None): return Sig(s.name) if obj is not None else s
class DC:
    def emit(s, a, b, roles): log.append("changed:%d-%d:%s" % (a, b, ",".join(NAMES.get(r, str(r)) for r in roles)))
class QAbstractListModel:
    def __init__(s, parent=None): s.dataChanged = DC()
    def index(s, i, c=0, p=None): return i
    def beginResetModel(s): log.append("begin_reset")
    def endResetModel(s): log.append("end_reset")
class QModelIndex:
    pass
class Ix:
    def __init__(s, i): s.i = i
    def isValid(s): return True
    def row(s): return s.i
armed = []
class QTimer:
    @staticmethod
    def singleShot(ms, fn): log.append("arm:%d" % ms); armed.append(fn)
class QByteArray(bytes):
    pass
class Qt:
    class ItemDataRole: UserRole = 256
QC.QAbstractListModel = QAbstractListModel; QC.QModelIndex = QModelIndex; QC.QTimer = QTimer; QC.QByteArray = QByteArray; QC.Qt = Qt; QC.pyqtSignal = pyqtSignal
import backend as B
import model as M
clk = [0.0]
import time as _rt
M.time = types.SimpleNamespace(time=lambda: clk[0], localtime=lambda t=None: _rt.localtime(clk[0] if t is None else t), mktime=_rt.mktime)
NAMES = {M.ChannelModel.NOW: "NOW", M.ChannelModel.NEXT: "NEXT", M.ChannelModel.BLOCKS: "BLOCKS", M.ChannelModel.FAV: "FAV"}
ROLE = {"NAME": 0, "NUM": M.ChannelModel.NUM, "ICON": M.ChannelModel.ICON, "NOW": M.ChannelModel.NOW, "NEXT": M.ChannelModel.NEXT, "FAV": M.ChannelModel.FAV, "BLOCKS": M.ChannelModel.BLOCKS}
cases = json.load(open(sys.argv[1]))
def rep(v): return json.loads(json.dumps(v))
out = []
for c in cases:
    log.clear(); armed.clear(); clk[0] = c["now"]
    m = M.ChannelModel()
    res = []
    # the signals' receivers: record the asks
    class W:
        def __init__(s, n): s.n = n
        def emit(s, sid): log.append("%s:%s" % (s.n, json.dumps(sid)))
    ChannelModel = M.ChannelModel
    m.__dict__["wantEpg"] = W("want_epg"); m.__dict__["wantWeek"] = W("want_week")
    m.setRows([dict(r) for r in c["rows"]], set(c["favs"]))
    for op in c["ops"]:
        k = op[0]
        try:
            if k == "set_rows": m.setRows([dict(r) for r in op[1]], set(op[2])); r = None
            elif k == "set_epg": m.setEpg(op[1], json.loads(json.dumps(op[2]))); r = None
            elif k == "set_week": m.setWeek(op[1], op[2]); r = None
            elif k == "set_day": m.setDay(op[1]); r = m.day
            elif k == "set_fav": m.setFav(op[1], op[2]); r = None
            elif k == "clear_epg": m.clearEpg(); r = None
            elif k == "data": r = m.data(Ix(op[1]), ROLE[op[2]])
            elif k == "blocks": r = m.blocks(op[1])
            elif k == "advance": clk[0] += op[1]; r = None
            elif k == "batch": m.batch_ms = op[1]; r = None
            elif k == "flush":
                fs = list(armed); armed.clear()
                for f in fs: f()
                r = len(fs)
            elif k == "window": r = list(m.window())
            elif k == "archive_days": r = m.archive_days(op[1])
            elif k == "day_start": r = M.day_start(op[1])
            res.append({"ok": rep(r)})
        except Exception as e:
            res.append({"err": type(e).__name__})
    out.append({"res": res, "log": list(log)})
print(json.dumps(out))
