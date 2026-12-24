#!/usr/bin/env bash
# Step C, run inside Ubuntu 22.04 by run.sh: builds the app against the Qt (step A) and the libmpv (step B) made there.
# The build folder is kept in /work/build-app, so a second run only recompiles what changed. CLEAN=1 starts again.
set -euo pipefail
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR
trap '[ -n "${OWNER:-}" ] && chown -R "$OWNER" /work 2>/dev/null || true' EXIT
export LC_ALL=C.UTF-8 PATH=/usr/local/bin:$PATH
qt="$(cat /work/qt-prefix.txt)"; prefix=/work/prefix; ff=/work/ffmpeg
[ -e "$prefix/lib/libmpv.so" ] || { echo "Run step_b.sh first (no libmpv in $prefix)"; exit 1; }
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig:$ff/lib/pkgconfig"
export LD_LIBRARY_PATH="$prefix/lib:$ff/lib:$qt/lib"
build=/work/build-app
[ -z "${CLEAN:-}" ] || rm -rf "$build"
cmake -S /src -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DARMCHAIR_APP=ON -DCMAKE_PREFIX_PATH="$qt"
cmake --build "$build" -j"$(nproc)" --target armchairiptv
ls -la "$build/armchairiptv"
echo "-- libraries it cannot find (should be none):"
ldd "$build/armchairiptv" | grep 'not found' || echo "   none"
echo "-- the newest glibc / libstdc++ it asks for (must be 2.35 / 3.4.30 or less):"
objdump -T "$build/armchairiptv" | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1
objdump -T "$build/armchairiptv" | grep -o 'GLIBCXX_[0-9.]*' | sort -uV | tail -1 || true
echo "Step C is done."
