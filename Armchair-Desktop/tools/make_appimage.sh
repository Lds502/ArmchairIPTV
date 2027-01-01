#!/usr/bin/env bash
# Builds ArmchairIPTV-<arch>.AppImage (x86_64, or aarch64 on a 64-bit ARM computer such as a Raspberry Pi) from a finished build of the C++ app. Needs internet (it fetches linuxdeploy and appimagetool).
#
#   bash tools/make_appimage.sh [build folder] [folder for the AppImage]
#
# The build folder defaults to ./build (the one with the `armchairiptv` program in it), the output folder to the one above the source.
# Run it on the computer you built on, after:   cmake -S . -B build -DARMCHAIR_APP=ON && cmake --build build -j --target armchairiptv
#
# What goes in the AppImage (default, "full"): the program, Qt (including the Wayland plugin), pcre2 and zlib, and now also libmpv
# with ffmpeg and everything else libmpv needs (libplacebo, libass, codecs ...). The computer it runs on no longer needs mpv installed.
# What stays out, on purpose, as in every AppImage with video: the graphics stack and drivers (OpenGL/EGL, Vulkan, libdrm, NVIDIA, Mesa) and the
# sound servers' libraries (PulseAudio, PipeWire, ALSA, JACK). They have to match the computer's own drivers and servers. The VA-API library (libva) IS packed: the bundled ffmpeg needs a recent one (2.21+), and a newer libva loads the computer's older video drivers fine (AppRun points it at the drivers).
# ARMCHAIR_LIGHT=1 makes the old "light" kind instead: libmpv and ffmpeg left out, taken from the computer (it then needs mpv's library installed).
# glibc is never packed, so an AppImage runs on the system it was built on and newer ones. For other people's computers, build it on an old
# distribution (Ubuntu 22.04): that is the next stage, not this script.
set -euo pipefail
trap 'echo "FAILED at line $LINENO: $BASH_COMMAND" >&2' ERR
case "$(uname -m)" in
  x86_64|amd64) ARCH=x86_64 ;;
  aarch64|arm64) ARCH=aarch64 ;;
  *) echo "This computer is $(uname -m); only x86_64 and aarch64 (64-bit ARM) are supported."; exit 1 ;;
esac
here="$(cd "$(dirname "$0")" && pwd)"
src="$(dirname "$here")"
build="${1:-$src/build}"
out="${2:-$(dirname "$src")}"
bin="$build/armchairiptv"
icon="$here/icons/armchairiptv-256.png"

[ -x "$bin" ] || { echo "No program at $bin. Build it first:"; echo "  cmake -S . -B build -DARMCHAIR_APP=ON && cmake --build build -j --target armchairiptv"; exit 1; }
[ -f "$icon" ] || { echo "No icon at $icon"; exit 1; }
command -v curl >/dev/null || { echo "curl is needed"; exit 1; }
qmake="${QMAKE:-$(command -v qmake6 || command -v qmake-qt6 || command -v qmake || true)}"
[ -n "$qmake" ] || { echo "qmake (Qt 6) was not found. Arch: qt6-base; Fedora: qt6-qtbase-devel. Or set QMAKE=/path/to/qmake6"; exit 1; }
"$qmake" -query QT_VERSION | grep -q '^6\.' || { echo "$qmake is not Qt 6"; exit 1; }

tools="${XDG_CACHE_HOME:-$HOME/.cache}/armchair-appimage-tools"
mkdir -p "$tools"
fetch() {   # fetch <file> <url>: once, kept for next time
  [ -x "$tools/$1" ] && return 0
  echo "== downloading $1"
  curl -fL --retry 3 -o "$tools/$1.part" "$2" && mv "$tools/$1.part" "$tools/$1" && chmod +x "$tools/$1"
}
fetch linuxdeploy-$ARCH.AppImage https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-$ARCH.AppImage
fetch linuxdeploy-plugin-qt-$ARCH.AppImage https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-$ARCH.AppImage
fetch appimagetool-$ARCH.AppImage https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage

work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
app="$work/AppDir"
mkdir -p "$app/usr/bin" "$app/usr/share/applications"

echo "== the app"
install -m755 "$bin" "$app/usr/bin/armchairiptv"
cp -r "$src/fonts" "$app/usr/bin/fonts"            # the subtitle font (Open Sans), found next to the program
cat > "$work/armchairiptv.desktop" <<'R'
[Desktop Entry]
Type=Application
Name=ArmchairIPTV
Comment=Live TV, movies and shows from your IPTV provider, made for the sofa
Exec=armchairiptv
Icon=armchairiptv
Terminal=false
Categories=AudioVideo;Video;TV;
R
cp "$icon" "$work/armchairiptv.png"

echo "== Qt and libraries"
export APPIMAGE_EXTRACT_AND_RUN=1                 # no FUSE needed to run the build tools
export PATH="$tools:$PATH"                        # linuxdeploy finds its Qt plugin here
export QMAKE="$qmake"
export LINUXDEPLOY_OUTPUT_VERSION=cpp
qtplugins="$("$qmake" -query QT_INSTALL_PLUGINS)"

# The Qt tool that comes with linuxdeploy packs every Qt plugin on the computer (KDE's image formats among them, which pull in video codecs and fail
# on missing libraries). Only what the program uses is packed instead: the window system plugins, JPEG/GIF/SVG pictures, HTTPS, and the QML modules
# the screens import (QtQuick, QtQuick.Window, QtQuick.Effects, QtQml). Qt Multimedia is left out: the trailer preview needs the computer's ffmpeg,
# and the screens run without it.
qmlroot="$("$qmake" -query QT_INSTALL_QML)"
plug="$app/usr/plugins"; qmld="$app/usr/qml"
mkdir -p "$plug" "$qmld"
libs=()
addplug() {   # addplug <folder> <file>...: copy plugin files that exist, and have linuxdeploy follow their libraries
  local d="$1"; shift; local f
  for f in "$@"; do
    if [ -e "$qtplugins/$d/$f" ]; then mkdir -p "$plug/$d"; cp "$qtplugins/$d/$f" "$plug/$d/"; libs+=(--library "$plug/$d/$f"); fi
  done
}
addplug platforms libqxcb.so
for f in "$qtplugins"/platforms/libqwayland*.so; do if [ -e "$f" ]; then addplug platforms "$(basename "$f")"; fi; done
for f in "$qtplugins"/xcbglintegrations/*.so; do if [ -e "$f" ]; then addplug xcbglintegrations "$(basename "$f")"; fi; done
for f in "$qtplugins"/wayland-graphics-integration-client/*.so; do if [ -e "$f" ]; then addplug wayland-graphics-integration-client "$(basename "$f")"; fi; done
addplug wayland-shell-integration libxdg-shell.so libwl-shell-plugin.so
addplug wayland-decoration-client libbradient.so
addplug imageformats libqjpeg.so libqgif.so libqico.so libqsvg.so
addplug iconengines libqsvgicon.so
addplug platforminputcontexts libcomposeplatforminputcontextplugin.so
for f in "$qtplugins"/tls/*.so; do if [ -e "$f" ]; then addplug tls "$(basename "$f")"; fi; done
copyqml() {   # copyqml <module folder> [subfolders...]: the module's own files, and the named subfolders
  local m="$1"; shift; local f
  [ -d "$qmlroot/$m" ] || { echo "NOTE: QML module $m was not found in $qmlroot"; return 0; }
  mkdir -p "$qmld/$m"
  for f in "$qmlroot/$m"/*; do if [ -f "$f" ]; then cp "$f" "$qmld/$m/"; fi; done
  for f in "$@"; do if [ -d "$qmlroot/$m/$f" ]; then cp -r "$qmlroot/$m/$f" "$qmld/$m/$f"; fi; done
}
copyqml QtQml Models WorkerScript
copyqml QtQuick Window Effects
for so in $(find "$qmld" -name '*.so'); do libs+=(--library "$so"); done
printf '[Paths]\nPrefix = ..\nPlugins = plugins\nLibraries = lib\nQml2Imports = qml\n' > "$app/usr/bin/qt.conf"
# Light kind only: everything libmpv needs (ffmpeg, libplacebo, codecs ...) is left out and comes from the computer with mpv. linuxdeploy reads
# the full dependency list of the program, libmpv's included, so those are named here: every library libmpv pulls in that Qt and the program do not need.
sonames() { ldd "$1" 2>/dev/null | awk '/=>/ {print $1}' || true; }
light="${ARMCHAIR_LIGHT:-}"
mpvlib="$(ldd "$bin" | awk '/libmpv\.so/ && !d {print $3; d=1}' || true)"
[ -n "$mpvlib" ] || { echo "The program is not linked to libmpv ($bin)"; exit 1; }
keep="$work/keep.txt"; : > "$keep"
excl=()
if [ -n "$light" ]; then
  for n in $(readelf -d "$bin" 2>/dev/null | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p' | { grep -v '^libmpv\.so' || true; }); do
    p="$(ldd "$bin" | awk -v n="$n" '$1==n && !d {print $3; d=1}' || true)"
    echo "$n" >> "$keep"; if [ -n "$p" ]; then sonames "$p" >> "$keep"; fi
  done
  # libraries the Qt plugins need are kept too (libjpeg for JPEG pictures, say), even if libmpv also uses them
  for so in $(find "$plug" "$qmld" -name '*.so'); do sonames "$so" >> "$keep"; done
  sort -u -o "$keep" "$keep"
  if [ -s "$keep" ]; then
    while read -r n; do grep -qxF "$n" "$keep" || excl+=(--exclude-library "$n"); done < <(sonames "$mpvlib")
  fi
  for g in 'libmpv.so*' 'libav*' 'libsw*' 'libpostproc*' 'libva*' 'libvdpau*'; do excl+=(--exclude-library "$g"); done
else
  echo "   packing libmpv ($mpvlib) with its libraries"
fi
for g in 'libGL.so*' 'libGLX*' 'libGLdispatch*' 'libOpenGL.so*' 'libEGL.so*' 'libvulkan*' \
         'libdrm*' 'libgbm*' 'libnvidia*' 'libcuda*' 'libnvcuvid*' 'libasound*' 'libpulse*' 'libpipewire*' 'libjack*' 'libspa*' \
         'libwayland-client*' 'libwayland-server*' 'libwayland-cursor*' 'libwayland-egl*'; do
  excl+=(--exclude-library "$g")
done
echo "   leaving out ${#excl[@]} graphics, sound and (light kind) video libraries (they come from the computer)"
"$tools/linuxdeploy-$ARCH.AppImage" --appdir "$app" \
  --executable "$app/usr/bin/armchairiptv" \
  --desktop-file "$work/armchairiptv.desktop" --icon-file "$work/armchairiptv.png" --icon-filename armchairiptv \
  "${libs[@]}" "${excl[@]}"
ls "$plug"/platforms/*.so
if ! ls "$plug"/platforms/libqwayland*.so >/dev/null 2>&1; then echo "NOTE: the Wayland platform plugin is not in the AppImage (Arch: qt6-wayland)."; fi

echo "== AppRun and checks"
# linuxdeploy makes AppRun a link to the program. A small script takes its place, so the bundled VA-API library finds the computer's own video drivers
# (each distribution keeps them in a different folder). Anything already set in LIBVA_DRIVERS_PATH wins.
rm -f "$app/AppRun"
cat > "$app/AppRun" <<'R'
#!/bin/sh
here="$(dirname "$(readlink -f "$0")")"
if [ -z "${LIBVA_DRIVERS_PATH:-}" ]; then
  p=""
  # the "freeworld" and "nonfree" folders first: they hold the drivers that can decode H.264 and HEVC (Fedora's plain ones cannot), and libva uses the first driver it finds
  for d in /usr/lib64/dri-nonfree /usr/lib64/dri-freeworld /usr/lib/x86_64-linux-gnu/dri-nonfree /usr/lib/x86_64-linux-gnu/dri /usr/lib/aarch64-linux-gnu/dri /usr/lib64/dri /usr/lib/dri /usr/lib64/va /usr/lib/va; do
    [ -d "$d" ] && p="${p:+$p:}$d"
  done
  [ -n "$p" ] && export LIBVA_DRIVERS_PATH="$p"
fi
exec "$here/usr/bin/armchairiptv" "$@"
R
chmod 755 "$app/AppRun"
bad=$(find "$app" \( -name 'libnvidia*' -o -name 'libGL.so*' -o -name 'libEGL.so*' -o -name 'libvulkan.so*' -o -name 'libdrm.so*' \) | head)
if [ -n "$bad" ]; then echo "A graphics library ended up inside the AppImage (it must come from the computer):"; echo "$bad"; exit 1; fi
if [ -n "$light" ]; then
  if find "$app" \( -name 'libmpv.so*' -o -name 'libavcodec*' \) | grep -q .; then echo "libmpv or ffmpeg ended up inside the light AppImage"; exit 1; fi
else
  find "$app" -name 'libmpv.so*' | grep -q . || { echo "libmpv did not get packed"; exit 1; }
  find "$app" -name 'libavcodec*' | grep -q . || { echo "ffmpeg (libavcodec) did not get packed"; exit 1; }
  echo "   packed: $(find "$app/usr/lib" -maxdepth 1 -name '*.so*' | wc -l) libraries"
fi

echo "== AppImage"
chmod -R a+rX "$app"   # other users must be able to read every file (appimagetool refuses otherwise)
mkdir -p "$out"
dest="$out/ArmchairIPTV-$ARCH.AppImage"
# Written under another name and then moved into place, so an old copy that is still running does not block it ("Text file busy")
rm -f "$dest.new"
ARCH=$ARCH "$tools/appimagetool-$ARCH.AppImage" "$app" "$dest.new"
mv -f "$dest.new" "$dest"
echo
echo "Made $dest ($(du -h "$dest" | cut -f1))"
echo "Run it with:  $dest --player embed"
if [ -n "$light" ]; then echo "It needs mpv's library on the computer it runs on (Arch: mpv, Fedora: mpv-libs)."; else echo "It carries libmpv and ffmpeg; it needs the computer's graphics drivers, a glibc as new as this computer's, and PulseAudio or PipeWire for sound."; fi
