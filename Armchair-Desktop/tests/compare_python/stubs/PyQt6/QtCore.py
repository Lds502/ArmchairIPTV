class QSettings:
    """A dictionary standing in for QSettings: the stores only use these four calls."""
    def __init__(self, data=None): self.d = dict(data or {})
    def value(self, key, default=None): return self.d.get(key, default)
    def setValue(self, key, value): self.d[key] = value
    def remove(self, key): self.d.pop(key, None)
    def allKeys(self): return list(self.d)


class QStandardPaths:
    """Only the cache folder: the guide's files go where ARM_EPG_CACHE says."""
    class StandardLocation:
        CacheLocation = 1
    @staticmethod
    def writableLocation(loc):
        import os
        return os.environ.get("ARM_EPG_CACHE", "/tmp/cc_epg_py")
