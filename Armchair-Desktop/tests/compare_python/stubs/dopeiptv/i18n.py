class LocalizedError(Exception):
    def __init__(self, key="", **kw):
        super().__init__(key); self.kw = kw
def tr(key, **kw): return key
