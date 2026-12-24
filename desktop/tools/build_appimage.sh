#!/usr/bin/env bash
# One command to make the distributable AppImage, built inside Ubuntu 22.04 (see jammy/run.sh):
#   bash tools/build_appimage.sh
# The first time it also sets up the Ubuntu system, Qt and libmpv (about 30 minutes, steps A and B). After that only the app is rebuilt (a minute or two).
# The AppImage appears next to the source folder: ArmchairIPTV-cpp-x86_64.AppImage
#   FORCE=1 bash tools/build_appimage.sh     builds libmpv again (to pick up a newer mpv or libplacebo)
#   CLEAN=1 bash tools/build_appimage.sh     rebuilds the app from nothing
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
cache="${XDG_CACHE_HOME:-$HOME/.cache}/armchair-jammy"
if [ ! -f "$cache/work/qt-prefix.txt" ] || [ -n "${FORCE:-}" ]; then bash "$here/jammy/run.sh" step_a.sh; fi
if [ ! -e "$cache/work/prefix/lib/libmpv.so" ] || [ -n "${FORCE:-}" ]; then bash "$here/jammy/run.sh" step_b.sh; fi
bash "$here/jammy/run.sh" step_c.sh
bash "$here/jammy/run.sh" step_d.sh
