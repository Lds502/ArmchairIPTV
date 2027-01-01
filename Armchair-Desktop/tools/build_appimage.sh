#!/usr/bin/env bash
# One command to make the distributable AppImage, built inside Ubuntu 22.04 so it only needs glibc 2.35 and runs on Ubuntu 22.04 and anything newer:
#
#   bash tools/build_appimage.sh
#
# The first time it also sets up the Ubuntu system, Qt and libmpv (about 30 minutes, steps A and B). After that only the app is rebuilt (a minute
# or two). The AppImage appears next to the source folder: ArmchairIPTV-x86_64.AppImage (ArmchairIPTV-aarch64.AppImage on a 64-bit ARM computer such as a Raspberry Pi 4 or 5)
#
#   FORCE=1 bash tools/build_appimage.sh     builds Qt's setup and libmpv again (to pick up a newer mpv or libplacebo)
#   CLEAN=1 bash tools/build_appimage.sh     rebuilds the app from nothing
#   bash tools/build_appimage.sh c           runs just one step: a (Qt and libraries), b (libmpv), c (the app), d (the AppImage)
#
# Needs one of: systemd-nspawn (uses sudo) or bubblewrap (bwrap, no sudo). Needs internet the first time (about 1 GB of downloads).
# The Ubuntu system is kept in ~/.cache/armchair-jammy (the "chroot"); no Docker or Podman is needed.
#
# How it is arranged: this one file has two halves. The bottom half runs on your computer: it sets up the Ubuntu system and starts this same file
# inside it as "--inside step_a" and so on. The steps themselves are the functions in the middle, which only make sense inside that system.
set -Eeuo pipefail   # (-E: the error note below also applies inside the steps)
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR

# The same file builds for 64-bit Intel/AMD (x86_64) and 64-bit ARM (aarch64: Raspberry Pi 4 and 5 with a 64-bit system). Everything that differs is named here.
case "$(uname -m)" in
  x86_64|amd64)  ARCH=x86_64;  QT_HOST=linux;       QT_ARCH=linux_gcc_64;    QT_DIR=gcc_64;    FF_KIND=linux64;    UB_ARCH=amd64; UB_NAME=jammy; UB_REL=22.04; UB_VERS="22.04.5 22.04.4 22.04.3"; APT_BASE=http://archive.ubuntu.com/ubuntu; APT_SEC=http://security.ubuntu.com/ubuntu ;;
  aarch64|arm64) ARCH=aarch64; QT_HOST=linux_arm64; QT_ARCH=linux_gcc_arm64; QT_DIR=gcc_arm64; FF_KIND=linuxarm64; UB_ARCH=arm64; UB_NAME=noble; UB_REL=24.04; UB_VERS="24.04.3 24.04.2 24.04.1 24.04"; APT_BASE=http://ports.ubuntu.com/ubuntu-ports; APT_SEC=http://ports.ubuntu.com/ubuntu-ports ;;
  *) echo "This computer is $(uname -m); only x86_64 and aarch64 (64-bit ARM) are supported."; exit 1 ;;
esac
APPIMAGE_NAME="ArmchairIPTV-$ARCH.AppImage"
# Intel/AMD builds on Ubuntu 22.04 (glibc 2.35, so the AppImage runs on old systems). The 64-bit ARM build has to use Ubuntu 24.04 (glibc 2.39): Qt's
# official ARM binaries need glibc 2.38, so they cannot run on 22.04. The ARM AppImage therefore runs on Raspberry Pi OS "Trixie" (glibc 2.41) and
# newer, but not on Bookworm (glibc 2.36).
[ "$UB_NAME" != noble ] || export PIP_BREAK_SYSTEM_PACKAGES=1 PIP_IGNORE_INSTALLED=1   # Ubuntu 24.04's pip refuses to install outside a venv, and cannot replace a package that apt installed

# --------------------------------------------------------------------------------------------------------------------------------------------
# Step A (inside Ubuntu 22.04): installs the compiler, the development libraries and a recent Qt (Ubuntu 22.04's own Qt is too old).
# --------------------------------------------------------------------------------------------------------------------------------------------
step_a() {
# Step A, run inside Ubuntu 22.04 by run.sh: installs the compiler, the development libraries and a recent Qt (Ubuntu 22.04's own Qt is too old),
# then prints what it found. Run it again any time; what is already there is kept.
set -euo pipefail
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR
trap '[ -n "${OWNER:-}" ] && chown -R "$OWNER" /work /out 2>/dev/null || true' EXIT
export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8

echo "== the package sources"
rm -f /etc/apt/sources.list.d/ubuntu.sources   # 24.04 keeps its sources there; they would repeat the ones below
cat > /etc/apt/sources.list <<R
deb $APT_BASE $UB_NAME main universe
deb $APT_BASE $UB_NAME-updates main universe
deb $APT_SEC $UB_NAME-security main universe
R
echo 'APT::Sandbox::User "root";' > /etc/apt/apt.conf.d/99armchair
apt-get update

echo "== compiler and libraries"
pkgs="libsm-dev libice-dev libxi-dev libxrender-dev libxcb-xinput-dev build-essential cmake ninja-build pkg-config git curl ca-certificates xz-utils python3 python3-pip python3-venv nasm yasm patchelf file wget libgl1-mesa-dev libegl1-mesa-dev libgles2-mesa-dev libvulkan-dev libx11-dev libx11-xcb-dev libxext-dev libxrandr-dev libxv-dev libxss-dev libxpresent-dev libxinerama-dev libxkbcommon-dev libxkbcommon-x11-dev libxcb1-dev libxcb-glx0-dev libxcb-icccm4-dev libxcb-image0-dev libxcb-keysyms1-dev libxcb-randr0-dev libxcb-render-util0-dev libxcb-shape0-dev libxcb-shm0-dev libxcb-sync-dev libxcb-xfixes0-dev libxcb-xinerama0-dev libxcb-xkb-dev libxcb-cursor-dev libwayland-dev wayland-protocols libdrm-dev libgbm-dev libva-dev libfontconfig1-dev libfreetype-dev libharfbuzz-dev libfribidi-dev libass-dev libdbus-1-dev libglib2.0-dev libpulse-dev libasound2-dev libluajit-5.1-dev libuchardet-dev libjpeg-dev libssl-dev libpcre2-dev zlib1g-dev libcurl4-openssl-dev"
have=""
for p in $pkgs; do
  if apt-cache show "$p" >/dev/null 2>&1; then have="$have $p"; else echo "   (no package called $p in Ubuntu $UB_REL, skipped)"; fi
done
apt-get install -y --no-install-recommends $have

echo "== Qt (official build, from download.qt.io)"
python3 -m pip install --quiet --upgrade pip || true   # Ubuntu 24.04 installs pip itself and cannot upgrade it; the one it has is fine
python3 -m pip install --quiet aqtinstall meson
qtroot=/work/qt
want="${QT_SERIES:-6.8}"
ver="$(python3 -m aqt list-qt "$QT_HOST" desktop --spec "$want" 2>/dev/null | tr ' ' '\n' | grep -E "^$want\.[0-9]+$" | sort -V | tail -1 || true)"
[ -n "$ver" ] || { echo "aqt found no Qt $want. Versions it knows:"; python3 -m aqt list-qt "$QT_HOST" desktop || true; exit 1; }
if [ ! -x "$qtroot/$ver/$QT_DIR/bin/qmake" ]; then
  echo "   installing Qt $ver"
  python3 -m aqt install-qt "$QT_HOST" desktop "$ver" "$QT_ARCH" --outputdir "$qtroot"
fi
echo "$qtroot/$ver/$QT_DIR" > /work/qt-prefix.txt

# The qmake in Qt's official 64-bit ARM builds crashes on "qmake -query" (a known Qt fault). The app is built with CMake, which does not need qmake,
# but the AppImage tools ask it where Qt's files are. If it crashes, it is kept as qmake.real and a small stand-in that answers -query takes its place.
qbin="$qtroot/$ver/$QT_DIR/bin"
if ! "$qbin/qmake" -query QT_VERSION >/dev/null 2>&1; then
  echo "   this Qt's qmake crashes on -query; putting a stand-in in front of it"
  [ -e "$qbin/qmake.real" ] || mv "$qbin/qmake" "$qbin/qmake.real"
  cat > "$qbin/qmake" <<'SHIM'
#!/bin/sh
# Stands in for qmake's "-query" (the real one crashes). Anything else goes to the real qmake.
here="$(cd "$(dirname "$0")" && pwd)"
P="$(dirname "$here")"
V="$(basename "$(dirname "$P")")"
props() {
  printf '%s\n' "QT_SYSROOT:" "QT_INSTALL_PREFIX:$P" "QT_INSTALL_ARCHDATA:$P" "QT_INSTALL_DATA:$P" "QT_INSTALL_DOCS:$P/doc" \
    "QT_INSTALL_HEADERS:$P/include" "QT_INSTALL_LIBS:$P/lib" "QT_INSTALL_LIBEXECS:$P/libexec" "QT_INSTALL_BINS:$P/bin" \
    "QT_INSTALL_TESTS:$P/tests" "QT_INSTALL_PLUGINS:$P/plugins" "QT_INSTALL_IMPORTS:$P/imports" "QT_INSTALL_QML:$P/qml" \
    "QT_INSTALL_TRANSLATIONS:$P/translations" "QT_INSTALL_EXAMPLES:$P/examples" "QT_INSTALL_DEMOS:$P/examples" \
    "QT_HOST_PREFIX:$P" "QT_HOST_DATA:$P" "QT_HOST_BINS:$P/bin" "QT_HOST_LIBS:$P/lib" \
    "QMAKE_SPEC:linux-g++" "QMAKE_XSPEC:linux-g++" "QMAKE_VERSION:3.1" "QT_VERSION:$V"
}
if [ "$1" = "-query" ]; then
  if [ -z "$2" ]; then props; else props | sed -n "s/^$2://p"; fi
  exit 0
fi
exec "$here/qmake.real" "$@"
SHIM
  chmod +x "$qbin/qmake"
  "$qbin/qmake" -query QT_VERSION
fi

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
}

# --------------------------------------------------------------------------------------------------------------------------------------------
# Step B (inside Ubuntu 22.04): builds libmpv and the libraries it needs, so they only need glibc 2.35.
# --------------------------------------------------------------------------------------------------------------------------------------------
step_b() {
# Step B, run inside Ubuntu 22.04 by run.sh: libmpv (and the libraries it needs) built here, so they only need glibc 2.35.
#   ffmpeg      a ready-made shared build (BtbN's, made on an old glibc), instead of an hour of compiling
#   libplacebo  built from its latest release (Ubuntu 22.04's is far too old for current mpv)
#   mpv         built from its latest release as a library only
# Everything goes under /work/prefix (kept between runs). FORCE=1 builds again. Variables: FFMPEG_URL, MPV_TAG, PLACEBO_TAG.
set -euo pipefail
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR
trap '[ -n "${OWNER:-}" ] && chown -R "$OWNER" /work /out 2>/dev/null || true' EXIT
export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8 PATH=/usr/local/bin:$PATH
prefix=/work/prefix; ff=/work/ffmpeg; srcd=/work/src
mkdir -p "$prefix" "$ff" "$srcd"
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig:$ff/lib/pkgconfig"
export LD_LIBRARY_PATH="$prefix/lib:$ff/lib"
jobs="$(nproc)"

if [ -z "${FORCE:-}" ] && [ -e "$prefix/lib/libmpv.so" ]; then echo "libmpv is already built in $prefix (FORCE=1 builds it again)"; else

echo "== a few more packages"
apt-get update -qq
apt-get install -y --no-install-recommends liblcms2-dev libxxhash-dev libegl-dev libgl-dev libpng-dev hwdata libxfixes-dev libxcb-dri3-dev libxcb-present-dev
python3 -m pip install --quiet jinja2 markupsafe meson

echo "== ffmpeg (ready-made shared build)"
url="${FFMPEG_URL:-}"
if [ -z "$url" ] && [ ! -e "$ff/lib/libavcodec.so" ]; then
  # the file names change with each ffmpeg release, so ask GitHub what is there: the newest numbered release (n8.0 ...), else the master build
  url="$(curl -fsSL --retry 3 https://api.github.com/repos/BtbN/FFmpeg-Builds/releases/tags/latest | python3 -c '
import json, re, sys
urls = [a["browser_download_url"] for a in json.load(sys.stdin)["assets"]]
urls = [u for u in urls if sys.argv[1] + "-gpl-shared" in u and u.endswith(".tar.xz")]
def ver(u):
    m = re.search(r"ffmpeg-n(\d+)\.(\d+)", u)
    return (int(m.group(1)), int(m.group(2))) if m else (0, 0)
urls.sort(key=ver)
print(urls[-1] if urls else "")
' "$FF_KIND")"
  [ -n "$url" ] || { echo "Could not find a $FF_KIND-gpl-shared ffmpeg build on GitHub. Set FFMPEG_URL to one."; exit 1; }
  echo "   $url"
fi
if [ ! -e "$ff/lib/libavcodec.so" ]; then
  curl -fL --retry 3 -o /work/ffmpeg.tar.xz "$url"
  rm -rf /work/ffmpeg-unpack; mkdir -p /work/ffmpeg-unpack
  tar -xf /work/ffmpeg.tar.xz -C /work/ffmpeg-unpack --strip-components=1
  rm -rf "$ff"; mv /work/ffmpeg-unpack "$ff"
  for f in "$ff"/lib/pkgconfig/*.pc; do sed -i "s|^prefix=.*|prefix=$ff|" "$f"; done
fi
ls "$ff/lib" | grep -E '^libav(codec|format|util)\.so' | head -3
pkg-config --modversion libavcodec

latest() {   # latest <git url>: the newest plain version tag (v1.2.3)
  git ls-remote --tags --refs "$1" 'v*' | sed 's|.*refs/tags/||' | grep -E '^v[0-9]+\.[0-9]+(\.[0-9]+)?$' | sort -V | tail -1
}

clone() {   # clone <url> <tag> <folder> [recursive]: shows progress, gives up on a stalled connection and tries again
  local i
  for i in 1 2 3; do
    rm -rf "$3"
    if GIT_TERMINAL_PROMPT=0 git -c advice.detachedHead=false -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=30 clone --progress --depth 1 ${4:+--recursive --shallow-submodules} --branch "$2" "$1" "$3"; then return 0; fi
    echo "   the download failed or stalled, trying again ($i of 3)"; sleep 3
  done
  return 1
}

echo "== libplacebo"
if [ -e "$prefix/lib/libplacebo.so" ]; then echo "   already built"; else
ptag="${PLACEBO_TAG:-$(latest https://github.com/haasn/libplacebo.git)}"; echo "   $ptag"
rm -rf "$srcd/libplacebo"
clone https://github.com/haasn/libplacebo.git "$ptag" "$srcd/libplacebo" recursive
meson setup "$srcd/libplacebo/build" "$srcd/libplacebo" --prefix "$prefix" --libdir lib --buildtype release \
  -Dvulkan=disabled -Dopengl=enabled -Dd3d11=disabled -Dglslang=disabled -Dshaderc=disabled -Dlcms=enabled -Ddemos=false -Dtests=false -Dbench=false
ninja -C "$srcd/libplacebo/build" -j"$jobs"
ninja -C "$srcd/libplacebo/build" install
fi

echo "== libdrm"
# Ubuntu 22.04 has libdrm 2.4.113; current mpv needs 2.4.114 or newer for its DRM video-device support, which is what lets hardware decoding open the graphics chip
if [ -e "$prefix/lib/libdrm.so" ]; then echo "   already built"; else
dtag="${LIBDRM_TAG:-$(git ls-remote --tags --refs https://gitlab.freedesktop.org/mesa/drm.git 'libdrm-*' | sed 's|.*refs/tags/||' | grep -E '^libdrm-2\.4\.[0-9]+$' | sort -V | tail -1)}"; echo "   $dtag"
[ -n "$dtag" ] || { echo "Could not find a libdrm release. Set LIBDRM_TAG."; exit 1; }
rm -rf "$srcd/libdrm"
clone https://gitlab.freedesktop.org/mesa/drm.git "$dtag" "$srcd/libdrm"
dopts=()
for o in tests=false man-pages=disabled valgrind=disabled cairo-tests=disabled intel=disabled radeon=disabled amdgpu=disabled nouveau=disabled vmwgfx=disabled \
         freedreno=disabled omap=disabled exynos=disabled tegra=disabled vc4=disabled etnaviv=disabled; do
  if grep -q "option('${o%%=*}'" "$srcd/libdrm/meson.options" 2>/dev/null || grep -q "option('${o%%=*}'" "$srcd/libdrm/meson_options.txt" 2>/dev/null; then dopts+=("-D$o"); fi
done
meson setup "$srcd/libdrm/build" "$srcd/libdrm" --prefix "$prefix" --libdir lib --buildtype release "${dopts[@]}"
ninja -C "$srcd/libdrm/build" -j"$jobs"
ninja -C "$srcd/libdrm/build" install
fi

echo "== libdisplay-info"
# mpv's DRM support wants this, and Ubuntu 22.04 does not have it
if [ -e "$prefix/lib/libdisplay-info.so" ]; then echo "   already built"; else
itag="${LIBDISPLAY_TAG:-$(git ls-remote --tags --refs https://gitlab.freedesktop.org/emersion/libdisplay-info.git | sed 's|.*refs/tags/||' | grep -E '^[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1)}"; echo "   $itag"
[ -n "$itag" ] || { echo "Could not find a libdisplay-info release. Set LIBDISPLAY_TAG."; exit 1; }
rm -rf "$srcd/libdisplay-info"
clone https://gitlab.freedesktop.org/emersion/libdisplay-info.git "$itag" "$srcd/libdisplay-info"
meson setup "$srcd/libdisplay-info/build" "$srcd/libdisplay-info" --prefix "$prefix" --libdir lib --buildtype release
ninja -C "$srcd/libdisplay-info/build" -j"$jobs"
ninja -C "$srcd/libdisplay-info/build" install
fi

echo "== nv-codec-headers"
if [ "$ARCH" != x86_64 ]; then echo "   (NVIDIA decoding is for Intel/AMD computers, skipped on $ARCH)"; else
# Headers only (no library): they let mpv hand NVIDIA's decoded pictures straight to the graphics card ("nvdec", not the slower "nvdec-copy"). The NVIDIA driver is found when the program runs.
if [ -e "$prefix/lib/pkgconfig/ffnvcodec.pc" ]; then echo "   already installed"; else
ntag="${NVCODEC_TAG:-$(git ls-remote --tags --refs https://github.com/FFmpeg/nv-codec-headers.git 'n*' | sed 's|.*refs/tags/||' | grep -E '^n[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1)}"; echo "   $ntag"
[ -n "$ntag" ] || { echo "Could not find an nv-codec-headers release. Set NVCODEC_TAG."; exit 1; }
rm -rf "$srcd/nv-codec-headers"
clone https://github.com/FFmpeg/nv-codec-headers.git "$ntag" "$srcd/nv-codec-headers"
make -C "$srcd/nv-codec-headers" install PREFIX="$prefix" LIBDIR=lib
fi
fi

echo "== libva"
# The bundled ffmpeg needs vaMapBuffer2 (libva 2.21 or newer) and Ubuntu 24.04 has 2.20, so a current libva travels with the AppImage.
# A newer libva loads the computer's older video drivers fine; AppRun tells it where those drivers are.
if [ -e "$prefix/lib/libva.so.2" ] && pkg-config --atleast-version=1.22 libva 2>/dev/null; then echo "   already built"; else
vtag="${LIBVA_TAG:-$(git ls-remote --tags --refs https://github.com/intel/libva.git | sed 's|.*refs/tags/||' | grep -E '^[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1)}"; echo "   $vtag"
[ -n "$vtag" ] || { echo "Could not find a libva release. Set LIBVA_TAG."; exit 1; }
rm -rf "$srcd/libva"
clone https://github.com/intel/libva.git "$vtag" "$srcd/libva"
vopts=()
vfile=""; for f in "$srcd/libva/meson.options" "$srcd/libva/meson_options.txt"; do if [ -f "$f" ]; then vfile="$f"; break; fi; done
for o in with_x11=yes with_glx=no with_wayland=no with_win32=no disable_drm=false; do
  if [ -n "$vfile" ] && grep -q "option('${o%%=*}'" "$vfile"; then vopts+=("-D$o"); fi
done
meson setup "$srcd/libva/build" "$srcd/libva" --prefix "$prefix" --libdir lib --buildtype release "${vopts[@]}"
ninja -C "$srcd/libva/build" -j"$jobs"
ninja -C "$srcd/libva/build" install
pkg-config --modversion libva
fi

echo "== mpv (as a library)"
mtag="${MPV_TAG:-$(latest https://github.com/mpv-player/mpv.git)}"; echo "   $mtag"
rm -rf "$srcd/mpv"
clone https://github.com/mpv-player/mpv.git "$mtag" "$srcd/mpv"
# mpv renames its build options from release to release, so only the ones this version has are passed
optfile=""
for f in "$srcd/mpv/meson.options" "$srcd/mpv/meson_options.txt"; do if [ -f "$f" ]; then optfile="$f"; break; fi; done
[ -n "$optfile" ] || { echo "No meson options file in the mpv source"; exit 1; }
opts=()
want() {   # want <option> <value>
  if grep -q "option('$1'" "$optfile"; then opts+=("-D$1=$2"); else echo "   (this mpv has no option $1, skipped)"; fi
}
cuda=enabled; [ "$ARCH" = x86_64 ] || cuda=disabled   # NVIDIA's decoder exists only on Intel/AMD computers
for o in libmpv=true cplayer=false tests=false gpl=true lua=luajit \
         vulkan=disabled shaderc=disabled vdpau=disabled cdda=disabled dvdnav=disabled libbluray=disabled \
         sdl2=disabled sdl2-audio=disabled sdl2-video=disabled sdl2-gamepad=disabled caca=disabled sixel=disabled jack=disabled openal=disabled \
         libarchive=disabled rubberband=disabled zimg=disabled manpage-build=disabled html-build=disabled pdf-build=disabled \
         vaapi=enabled egl=enabled gl=enabled cuda-hwaccel=$cuda cuda-interop=$cuda drm=enabled wayland=auto x11=auto pulse=auto alsa=auto pipewire=auto; do
  want "${o%%=*}" "${o#*=}"
done
meson setup "$srcd/mpv/build" "$srcd/mpv" --prefix "$prefix" --libdir lib --buildtype release "${opts[@]}"
echo "   what mpv will have (the zero-copy NVIDIA decoder needs cuda-interop):"
grep -E '^ +(cuda[a-z-]*|drm|vaapi[a-z-]*|egl-drm) +:' "$srcd/mpv/build/meson-logs/meson-log.txt" | sed 's/^ */      /' || true
ninja -C "$srcd/mpv/build" -j"$jobs"
ninja -C "$srcd/mpv/build" install
fi

echo
echo "== checking what was built"
ls "$prefix/lib" | grep -E '^libmpv|^libplacebo' || true
echo "-- libraries libmpv cannot find (should be none):"
ldd "$prefix/lib/libmpv.so" | grep 'not found' || echo "   none"
echo "-- the newest glibc / libstdc++ the libraries ask for (must be 2.35 or less on Intel/AMD, 2.39 or less on ARM):"
for f in "$prefix"/lib/*.so* "$ff"/lib/*.so*; do [ -f "$f" ] && objdump -T "$f" 2>/dev/null; done | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1
for f in "$prefix"/lib/*.so* "$ff"/lib/*.so*; do [ -f "$f" ] && objdump -T "$f" 2>/dev/null; done | grep -o 'GLIBCXX_[0-9.]*' | sort -uV | tail -1 || true
echo "-- mpv features:"
pkg-config --modversion mpv || true
grep -E 'vaapi|egl|wayland|x11|pulse|lua' "$srcd/mpv/build/meson-logs/meson-log.txt" 2>/dev/null | grep -E 'Run-time dependency (libva|egl|wayland-client|x11|libpulse|luajit)' | sort -u | head -12 || true
echo "Step B is done."
}

# --------------------------------------------------------------------------------------------------------------------------------------------
# Step C (inside Ubuntu 22.04): builds the app against the Qt (step A) and the libmpv (step B).
# --------------------------------------------------------------------------------------------------------------------------------------------
step_c() {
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
}

# --------------------------------------------------------------------------------------------------------------------------------------------
# Step D (inside Ubuntu 22.04): makes the AppImage from the step C build, with libmpv and ffmpeg inside.
# --------------------------------------------------------------------------------------------------------------------------------------------
step_d() {
# Step D, run inside Ubuntu 22.04 by run.sh: makes the AppImage from the step C build, with libmpv and ffmpeg inside.
# The result, ArmchairIPTV-<x86_64 or aarch64>.AppImage, lands in the folder above the source (next to the tarball's folder).
set -euo pipefail
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR
trap '[ -n "${OWNER:-}" ] && chown "$OWNER" /out/$APPIMAGE_NAME 2>/dev/null || true' EXIT
export LC_ALL=C.UTF-8 PATH=/usr/local/bin:$PATH
qt="$(cat /work/qt-prefix.txt)"; prefix=/work/prefix; ff=/work/ffmpeg
[ -x /work/build-app/armchairiptv ] || { echo "Run step_c.sh first"; exit 1; }
export LD_LIBRARY_PATH="$prefix/lib:$ff/lib:$qt/lib"
export QMAKE="$qt/bin/qmake"
bash /src/tools/make_appimage.sh /work/build-app /out
echo
echo "== what the AppImage still needs from the computer it runs on"
tmp="$(mktemp -d)"; cd "$tmp"
APPIMAGE_EXTRACT_AND_RUN=1 /out/$APPIMAGE_NAME --appimage-extract >/dev/null
bundled="$(ls squashfs-root/usr/lib | sort -u)"
for f in squashfs-root/usr/bin/armchairiptv squashfs-root/usr/lib/*.so*; do readelf -d "$f" 2>/dev/null | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p'; done | sort -u |
  grep -vxF "$bundled" | grep -vE '^(libc|libm|libdl|libpthread|librt|libresolv|libutil|ld-linux-x86-64|ld-linux-aarch64|libgcc_s|libstdc\+\+|libanl|libnsl)\.so' || true
echo "-- the newest glibc any packed library asks for (must be 2.35 or less):"
for f in squashfs-root/usr/bin/armchairiptv squashfs-root/usr/lib/*.so*; do objdump -T "$f" 2>/dev/null; done | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1
echo
echo "Done: $APPIMAGE_NAME"
}

# ---------------------------------------------------------------- on your computer
inside_ubuntu() {   # runs one step in the Ubuntu 22.04 system
  local step="$1"; shift || true
  local here src script cache root work out mode owner
  here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
  src="$(dirname "$here")"
  script="/src/tools/$(basename "${BASH_SOURCE[0]}")"
  cache="${XDG_CACHE_HOME:-$HOME/.cache}/armchair-jammy"
  root="$cache/rootfs"; work="$cache/work"
  out="${ARMCHAIR_OUT:-$(dirname "$src")}"
  mkdir -p "$cache" "$work" "$out"

  if command -v systemd-nspawn >/dev/null && command -v sudo >/dev/null; then mode=nspawn
  elif command -v bwrap >/dev/null; then mode=bwrap
  else echo "Neither systemd-nspawn nor bwrap (bubblewrap) is installed. Install one (Arch: pacman -S bubblewrap; Fedora: dnf install bubblewrap)."; exit 1; fi
  echo "== using $mode"

  if [ ! -x "$root/bin/bash" ]; then
    local tarball="$cache/ubuntu-base-$UB_REL-$UB_ARCH.tar.gz"
    if [ ! -s "$tarball" ]; then
      echo "== downloading the Ubuntu $UB_REL base system"
      local ok="" v
      for v in $UB_VERS; do
        if curl -fL --retry 3 -o "$tarball.part" "https://cdimage.ubuntu.com/ubuntu-base/releases/$UB_REL/release/ubuntu-base-$v-base-$UB_ARCH.tar.gz"; then mv "$tarball.part" "$tarball"; ok=1; break; fi
      done
      [ -n "$ok" ] || { echo "Could not download ubuntu-base $UB_REL from cdimage.ubuntu.com"; exit 1; }
    fi
    echo "== unpacking it"
    if [ "$mode" = nspawn ]; then sudo mkdir -p "$root"; sudo tar -xpf "$tarball" -C "$root" --exclude='dev/*'
    else mkdir -p "$root"; tar -xpf "$tarball" -C "$root" --exclude='dev/*'; fi
  fi

  owner="$(id -u):$(id -g)"
  echo "== running $step"
  if [ "$mode" = nspawn ]; then
    sudo systemd-nspawn -q -D "$root" --bind-ro="$src:/src" --bind="$work:/work" --bind="$out:/out" \
      --setenv=OWNER="$owner" --setenv=HOME=/root --setenv=FORCE="${FORCE:-}" --setenv=CLEAN="${CLEAN:-}" /bin/bash "$script" --inside "$step" "$@"
  else
    rm -f "$root/etc/resolv.conf"; : > "$root/etc/resolv.conf"
    bwrap --bind "$root" / --dev /dev --proc /proc --tmpfs /tmp --ro-bind "$src" /src --bind "$work" /work --bind "$out" /out \
      --ro-bind /etc/resolv.conf /etc/resolv.conf --unshare-user --uid 0 --gid 0 --share-net \
      --setenv HOME /root --setenv OWNER 0:0 --setenv FORCE "${FORCE:-}" --setenv CLEAN "${CLEAN:-}" --setenv PATH /usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin \
      /bin/bash "$script" --inside "$step" "$@"
  fi
}

# inside the Ubuntu system: run the step that was asked for
if [ "${1:-}" = "--inside" ]; then
  case "${2:-}" in
    step_a|step_b|step_c|step_d) "$2"; exit 0 ;;
    *) echo "unknown step '${2:-}'"; exit 1 ;;
  esac
fi

# on your computer: one step if named, else everything that is needed
cache="${XDG_CACHE_HOME:-$HOME/.cache}/armchair-jammy"
case "${1:-all}" in
  a|b|c|d) inside_ubuntu "step_$1"; exit 0 ;;
  all) ;;
  *) echo "usage: bash tools/build_appimage.sh [a|b|c|d]   (no argument = all the steps that are needed)"; exit 1 ;;
esac
if [ ! -f "$cache/work/qt-prefix.txt" ] || [ -n "${FORCE:-}" ]; then inside_ubuntu step_a; fi
if [ ! -e "$cache/work/prefix/lib/libmpv.so" ] || [ -n "${FORCE:-}" ]; then inside_ubuntu step_b; fi
inside_ubuntu step_c
inside_ubuntu step_d
