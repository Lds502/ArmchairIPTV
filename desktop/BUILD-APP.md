# First build of the app (needs Qt 6 and libmpv)

CachyOS/Arch: `sudo pacman -S --needed qt6-base qt6-declarative qt6-svg mpv pcre2 zlib cmake gcc pkgconf`

    cd armchair/desktop
    cmake -S . -B build -DARMCHAIR_APP=ON
    cmake --build build -j 2>&1 | tee build.log
    build/armchairiptv --demo --windowed

Send me `build.log` (or the first 40 error lines). Nothing in qt/, app/ or the QML hook-up has been compiled before, so expect a round or two of errors.

Settings are read from dopeIPTV's own file so playlists are shared. The folder name is `ARMCHAIR_ORG` (default `dopeiptv`). Check what yours is called with `ls ~/.config | grep -i dope`; if it differs, run with `ARMCHAIR_ORG=<name>`.

Not in this build yet: films/shows, search, favourites screens, playlist screens, catch-up/seek/recording, guide refresh, library, TMDB.

## AppImage

After a successful build, `bash tools/make_appimage.sh` makes `ArmchairIPTV-cpp-x86_64.AppImage` (it downloads linuxdeploy and appimagetool the first time, into `~/.cache/armchair-appimage-tools`).
Qt and the screens go inside; libmpv, ffmpeg and the graphics drivers do not, so they come from the computer it runs on. Not tested yet.

## Debug mode

The stutter checks (window hold-up watcher, `screen:`/`gpu:`/`drawing:`/`playback:`/`memory:` log lines, slow mpv call timing, timing the graphics chip on every picture) are off by default because they cost a little all the time. Turn them on with `--debug`, `ARMCHAIR_DEBUG=1`, or an empty file `~/.cache/armchairiptv/debug`. Debug mode also shows the key-hint strip at the bottom of the TV screen and logs every 300th picture drawn. Freeze reports (`FROZEN:`) and stall lines are always on.
