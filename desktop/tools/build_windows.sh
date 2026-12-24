#!/usr/bin/env bash
# Builds ArmchairIPTV for Windows and packs it as a folder and a zip you can unpack anywhere.
# Run it from the "MSYS2 UCRT64" shell (Start menu > MSYS2 > MSYS2 UCRT64), in the source folder:
#     bash tools/build_windows.sh
# The first run installs the compiler, Qt and libmpv with pacman (a few GB, 10-20 minutes). Later runs only rebuild the app.
#   CLEAN=1 bash tools/build_windows.sh      starts the build from nothing
# The result: dist/ArmchairIPTV/armchairiptv.exe (and ArmchairIPTV-windows-x64.zip next to it).
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
cd "$here"
case "${MSYSTEM:-}" in
  UCRT64|MINGW64|CLANG64) ;;
  *) echo "Open the 'MSYS2 UCRT64' shell from the Start menu and run this there (this shell is '${MSYSTEM:-not MSYS2}')."; exit 1 ;;
esac
P="$MINGW_PACKAGE_PREFIX"

echo "== 1/4  packages"
pacman -S --needed --noconfirm \
  "$P-gcc" "$P-cmake" "$P-ninja" "$P-pkgconf" "$P-ntldd" \
  "$P-qt6-base" "$P-qt6-declarative" "$P-qt6-svg" "$P-qt6-imageformats" "$P-qt6-shadertools" "$P-qt6-tools" \
  "$P-mpv" "$P-pcre2" "$P-zlib" zip

echo "== 2/4  build"
[ -n "${CLEAN:-}" ] && rm -rf build-win
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DARMCHAIR_APP=ON -DARMCHAIR_TESTS=OFF
cmake --build build-win -j"$(nproc)"
exe="build-win/armchairiptv.exe"
[ -f "$exe" ] || { echo "The build did not produce $exe"; exit 1; }

echo "== 3/4  pack"
out="dist/ArmchairIPTV"
rm -rf "$out"; mkdir -p "$out"
cp "$exe" "$out/"
cp -r qml "$out/qml"
cp -r fonts "$out/fonts"                       # the subtitle font (Open Sans), found next to the program
chmod -R u+rwX "$out"

qmake="$(command -v qmake6 || command -v qmake)"
qtplug="$("$qmake" -query QT_INSTALL_PLUGINS)"
qtqml="$("$qmake" -query QT_INSTALL_QML)"
mkdir -p "$out/plugins"
addplug() { local d="$1"; shift; for f in "$@"; do if [ -e "$qtplug/$d/$f" ]; then mkdir -p "$out/plugins/$d"; cp "$qtplug/$d/$f" "$out/plugins/$d/"; fi; done; }
addplug platforms qwindows.dll
addplug styles qmodernwindowsstyle.dll
addplug imageformats qjpeg.dll qgif.dll qico.dll qsvg.dll
addplug iconengines qsvgicon.dll
addplug tls qschannelbackend.dll qopensslbackend.dll
# only the QML modules the screens use (the rest would pull in a long list of libraries)
copyqml() { local m="$1"; shift; [ -d "$qtqml/$m" ] || { echo "NOTE: QML module $m not found in $qtqml"; return 0; }
  mkdir -p "$out/qml/$m"; for f in "$qtqml/$m"/*; do [ -f "$f" ] && cp "$f" "$out/qml/$m/"; done
  for s in "$@"; do [ -d "$qtqml/$m/$s" ] && cp -r "$qtqml/$m/$s" "$out/qml/$m/$s"; done; return 0; }
for need in imageformats/qjpeg.dll platforms/qwindows.dll; do [ -e "$out/plugins/$need" ] || echo "NOTE: $need is missing from the pack (posters or the window will not work)"; done
ls "$out/plugins/tls" 2>/dev/null | sed 's/^/   tls plugin: /' || true
copyqml QtQml Models WorkerScript
copyqml QtQuick Window Effects
printf '[Paths]\nPrefix = .\nPlugins = plugins\nQml2Imports = qml\n' > "$out/qt.conf"

# every DLL the program, the plugins and the QML modules need (Qt, libmpv and what libmpv uses: ffmpeg, libplacebo ...), found with ntldd
bindir="$(dirname "$(command -v gcc)")"
find "$out" \( -name '*.exe' -o -name '*.dll' \) > /tmp/armchair-bins.txt
: > /tmp/armchair-dlls.txt
while read -r f; do ntldd -R "$f" 2>/dev/null; done < /tmp/armchair-bins.txt \
  | sed -n 's/.*=> *\(.*\.dll\).*/\1/p' | tr '\\' '/' | sort -u \
  | while read -r d; do
      case "${d,,}" in */windows/*|*/system32/*) ;; *) [ -f "$d" ] && echo "$d" ;; esac
    done > /tmp/armchair-dlls.txt
while read -r d; do cp -n "$d" "$out/"; done < /tmp/armchair-dlls.txt
echo "   packed $(wc -l < /tmp/armchair-dlls.txt) libraries"
ls "$out"/libmpv*.dll >/dev/null 2>&1 || { echo "libmpv did not get packed"; exit 1; }
ls "$out"/plugins/platforms/qwindows.dll >/dev/null 2>&1 || { echo "the Windows platform plugin is missing"; exit 1; }

echo "== 4/4  zip"
rm -f dist/ArmchairIPTV-windows-x64.zip
( cd dist && zip -qr ArmchairIPTV-windows-x64.zip ArmchairIPTV )
echo "Done: $here/dist/ArmchairIPTV/armchairiptv.exe"
echo "      $here/dist/ArmchairIPTV-windows-x64.zip"
iscc="$(command -v iscc || true)"
if [ -z "$iscc" ]; then      # where Inno Setup 6 installs: for one user (the default for a user without administrator rights) or for everyone
  for d in "$(cygpath -u "${LOCALAPPDATA:-}" 2>/dev/null)/Programs/Inno Setup 6" "/c/Program Files (x86)/Inno Setup 6" "/c/Program Files/Inno Setup 6"; do
    if [ -f "$d/ISCC.exe" ]; then iscc="$d/ISCC.exe"; break; fi
  done
fi
ver="$(sed -n 's/.*VERSION = "\([0-9.]*\)".*/\1/p' core/prefs_data.h | head -1)"      # the app's version, written once, in core/prefs_data.h
if [ -n "$iscc" ]; then MSYS2_ARG_CONV_EXCL="*" "$iscc" "-DAppVersion=$ver" "$(cygpath -w tools/windows/armchairiptv.iss)" && echo "      $here/dist/ArmchairIPTV-$ver-setup.exe"; else echo "(Install Inno Setup 6 to also make a setup.exe; this script then makes it too.)"; fi
