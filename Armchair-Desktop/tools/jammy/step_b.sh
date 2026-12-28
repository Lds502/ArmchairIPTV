#!/usr/bin/env bash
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
urls = [u for u in urls if "linux64-gpl-shared" in u and u.endswith(".tar.xz")]
def ver(u):
    m = re.search(r"ffmpeg-n(\d+)\.(\d+)", u)
    return (int(m.group(1)), int(m.group(2))) if m else (0, 0)
urls.sort(key=ver)
print(urls[-1] if urls else "")
')"
  [ -n "$url" ] || { echo "Could not find a linux64-gpl-shared ffmpeg build on GitHub. Set FFMPEG_URL to one."; exit 1; }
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
# Headers only (no library): they let mpv hand NVIDIA's decoded pictures straight to the graphics card ("nvdec", not the slower "nvdec-copy"). The NVIDIA driver is found when the program runs.
if [ -e "$prefix/lib/pkgconfig/ffnvcodec.pc" ]; then echo "   already installed"; else
ntag="${NVCODEC_TAG:-$(git ls-remote --tags --refs https://github.com/FFmpeg/nv-codec-headers.git 'n*' | sed 's|.*refs/tags/||' | grep -E '^n[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1)}"; echo "   $ntag"
[ -n "$ntag" ] || { echo "Could not find an nv-codec-headers release. Set NVCODEC_TAG."; exit 1; }
rm -rf "$srcd/nv-codec-headers"
clone https://github.com/FFmpeg/nv-codec-headers.git "$ntag" "$srcd/nv-codec-headers"
make -C "$srcd/nv-codec-headers" install PREFIX="$prefix" LIBDIR=lib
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
for o in libmpv=true cplayer=false tests=false gpl=true lua=luajit \
         vulkan=disabled shaderc=disabled vdpau=disabled cdda=disabled dvdnav=disabled libbluray=disabled \
         sdl2=disabled sdl2-audio=disabled sdl2-video=disabled sdl2-gamepad=disabled caca=disabled sixel=disabled jack=disabled openal=disabled \
         libarchive=disabled rubberband=disabled zimg=disabled manpage-build=disabled html-build=disabled pdf-build=disabled \
         vaapi=enabled egl=enabled gl=enabled cuda-hwaccel=enabled cuda-interop=enabled drm=enabled wayland=auto x11=auto pulse=auto alsa=auto pipewire=auto; do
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
echo "-- the newest glibc / libstdc++ the libraries ask for (must be 2.35 or less):"
for f in "$prefix"/lib/*.so* "$ff"/lib/*.so*; do [ -f "$f" ] && objdump -T "$f" 2>/dev/null; done | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1
for f in "$prefix"/lib/*.so* "$ff"/lib/*.so*; do [ -f "$f" ] && objdump -T "$f" 2>/dev/null; done | grep -o 'GLIBCXX_[0-9.]*' | sort -uV | tail -1 || true
echo "-- mpv features:"
pkg-config --modversion mpv || true
grep -E 'vaapi|egl|wayland|x11|pulse|lua' "$srcd/mpv/build/meson-logs/meson-log.txt" 2>/dev/null | grep -E 'Run-time dependency (libva|egl|wayland-client|x11|libpulse|luajit)' | sort -u | head -12 || true
echo "Step B is done."
