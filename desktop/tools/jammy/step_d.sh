#!/usr/bin/env bash
# Step D, run inside Ubuntu 22.04 by run.sh: makes the AppImage from the step C build, with libmpv and ffmpeg inside.
# The result, ArmchairIPTV-cpp-x86_64.AppImage, lands in the folder above the source (next to the tarball's folder).
set -euo pipefail
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR
trap '[ -n "${OWNER:-}" ] && chown "$OWNER" /out/ArmchairIPTV-cpp-x86_64.AppImage 2>/dev/null || true' EXIT
export LC_ALL=C.UTF-8 PATH=/usr/local/bin:$PATH
qt="$(cat /work/qt-prefix.txt)"; prefix=/work/prefix; ff=/work/ffmpeg
[ -x /work/build-app/armchairiptv ] || { echo "Run step_c.sh first"; exit 1; }
export LD_LIBRARY_PATH="$prefix/lib:$ff/lib:$qt/lib"
export QMAKE="$qt/bin/qmake"
bash /src/tools/make_appimage.sh /work/build-app /out
echo
echo "== what the AppImage still needs from the computer it runs on"
tmp="$(mktemp -d)"; cd "$tmp"
APPIMAGE_EXTRACT_AND_RUN=1 /out/ArmchairIPTV-cpp-x86_64.AppImage --appimage-extract >/dev/null
bundled="$(ls squashfs-root/usr/lib | sort -u)"
for f in squashfs-root/usr/bin/armchairiptv squashfs-root/usr/lib/*.so*; do readelf -d "$f" 2>/dev/null | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p'; done | sort -u |
  grep -vxF "$bundled" | grep -vE '^(libc|libm|libdl|libpthread|librt|libresolv|libutil|ld-linux-x86-64|libgcc_s|libstdc\+\+|libanl|libnsl)\.so' || true
echo "-- the newest glibc any packed library asks for (must be 2.35 or less):"
for f in squashfs-root/usr/bin/armchairiptv squashfs-root/usr/lib/*.so*; do objdump -T "$f" 2>/dev/null; done | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1
echo "Step D is done."
