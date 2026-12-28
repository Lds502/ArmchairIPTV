import os
from pathlib import Path
def _epg_cache_dir(): return Path(os.environ.get("ARM_EPG_CACHE", "/tmp/cc_epg_py"))
