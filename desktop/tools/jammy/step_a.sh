#!/usr/bin/env bash
# Step A, run inside Ubuntu 22.04 by run.sh: installs the compiler, the development libraries and a recent Qt (Ubuntu 22.04's own Qt is too old),
# then prints what it found. Run it again any time; what is already there is kept.
set -euo pipefail
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR
trap '[ -n "${OWNER:-}" ] && chown -R "$OWNER" /work /out 2>/dev/null || true' EXIT
export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8

echo "== the package sources"
cat > /etc/apt/sources.list <<'R'
deb http://archive.ubuntu.com/ubuntu jammy main universe
deb http://archive.ubuntu.com/ubuntu jammy-updates main universe
deb http://security.ubuntu.com/ubuntu jammy-security main universe
R
echo 'APT::Sandbox::User "root";' > /etc/apt/apt.conf.d/99armchair
apt-get update

echo "== compiler and libraries"
pkgs="build-essential cmake ninja-build pkg-config git curl ca-certificates xz-utils python3 python3-pip python3-venv nasm yasm patchelf file wget libgl1-mesa-dev libegl1-mesa-dev libgles2-mesa-dev libvulkan-dev libx11-dev libx11-xcb-dev libxext-dev libxrandr-dev libxv-dev libxss-dev libxpresent-dev libxinerama-dev libxkbcommon-dev libxkbcommon-x11-dev libxcb1-dev libxcb-glx0-dev libxcb-icccm4-dev libxcb-image0-dev libxcb-keysyms1-dev libxcb-randr0-dev libxcb-render-util0-dev libxcb-shape0-dev libxcb-shm0-dev libxcb-sync-dev libxcb-xfixes0-dev libxcb-xinerama0-dev libxcb-xkb-dev libxcb-cursor-dev libwayland-dev wayland-protocols libdrm-dev libgbm-dev libva-dev libfontconfig1-dev libfreetype-dev libharfbuzz-dev libfribidi-dev libass-dev libdbus-1-dev libglib2.0-dev libpulse-dev libasound2-dev libluajit-5.1-dev libuchardet-dev libjpeg-dev libssl-dev libpcre2-dev zlib1g-dev libcurl4-openssl-dev"
have=""
for p in $pkgs; do
  if apt-cache show "$p" >/dev/null 2>&1; then have="$have $p"; else echo "   (no package called $p in Ubuntu 22.04, skipped)"; fi
done
apt-get install -y --no-install-recommends $have

echo "== Qt (official build, from download.qt.io)"
python3 -m pip install --quiet --upgrade pip
python3 -m pip install --quiet aqtinstall meson
qtroot=/work/qt
want="${QT_SERIES:-6.8}"
ver="$(python3 -m aqt list-qt linux desktop --spec "$want" 2>/dev/null | tr ' ' '\n' | grep -E "^$want\.[0-9]+$" | sort -V | tail -1 || true)"
[ -n "$ver" ] || { echo "aqt found no Qt $want. Versions it knows:"; python3 -m aqt list-qt linux desktop || true; exit 1; }
if [ ! -x "$qtroot/$ver/gcc_64/bin/qmake" ]; then
  echo "   installing Qt $ver"
  python3 -m aqt install-qt linux desktop "$ver" linux_gcc_64 --outputdir "$qtroot"
fi
echo "$qtroot/$ver/gcc_64" > /work/qt-prefix.txt

echo
echo "== what is here"
set +o pipefail                       # `ldd --version | head -1` ends with a harmless broken-pipe
gcc --version | head -1
cmake --version | head -1
ldd --version | head -1
"$(cat /work/qt-prefix.txt)/bin/qmake" -query QT_VERSION
ls "$(cat /work/qt-prefix.txt)/plugins/platforms/"
for p in libva libdrm wayland-client libass luajit; do printf '%s ' "$p"; pkg-config --modversion "$p"; done
echo "Step A is done."
