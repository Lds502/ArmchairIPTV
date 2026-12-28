# First build of the app (needs Qt 6 and libmpv)

CachyOS/Arch: `sudo pacman -S --needed qt6-base qt6-declarative qt6-svg mpv pcre2 zlib cmake gcc pkgconf`

    cd armchair/desktop
    cmake -S . -B build -DARMCHAIR_APP=ON
    cmake --build build -j 2>&1 | tee build.log
    build/armchairiptv --demo --windowed

Send me `build.log` (or the first 40 error lines). Nothing in qt/, app/ or the QML hook-up has been compiled before, so expect a round or two of errors.

Settings are read from dopeIPTV's own file so playlists are shared. The folder name is `ARMCHAIR_ORG` (default `dopeiptv`). Check what yours is called with `ls ~/.config | grep -i dope`; if it differs, run with `ARMCHAIR_ORG=<name>`.

Not in this build yet: films/shows, search, favourites screens, playlist screens, catch-up/seek/recording, guide refresh, library, TMDB.

## Demo mode (for screenshots)

`build/armchairiptv --demo --windowed` opens a made-up provider: 24 invented channels in six groups with a week of guide (three days of catch-up), 36 films and 15 shows with posters, plots, cast, seasons and episodes. Nothing in it is a real channel, programme, film or picture, so it is safe to photograph for the README. It needs no account and leaves your own playlists alone.

- The pictures are the files in `demo/art/`. The program finds them beside itself, in the source folder the build was made from, or in the folder named by `ARMCHAIR_DEMO_ART`. Without them the demo still works, with no artwork.
- Playing opens public test streams (Big Buck Bunny, Sintel and others), so it needs the internet. Every channel, film and episode plays one of them.
- The guide moves with the clock: there is always a programme on now, with the next few after it, and three days back for catch-up.
- To change the content, edit the tables at the top of `tools/make_demo.py` and run `python3 tools/make_demo.py` (needs Pillow). It rewrites `demo/art/` and `core/demo_data.h`.
- Screenshots: switch the theme, layout and poster size in Settings first. A `--windowed` window is whatever size you drag it to; for 1920x1080 shots drag it to the full screen size or use your desktop's screenshot tool.

## AppImage

`bash tools/build_appimage.sh` makes `ArmchairIPTV-x86_64.AppImage` next to the source folder. It is one script: it sets up an Ubuntu 22.04 system in `~/.cache/armchair-jammy` (needs `bubblewrap`, or `systemd-nspawn` with sudo), builds Qt's libraries and libmpv there the first time (about 30 minutes, about 1 GB of downloads), builds the app and packs it. After the first time it only rebuilds the app (a minute or two).
Qt and the screens go inside; libmpv and ffmpeg go inside too (built for glibc 2.35, so it runs on Ubuntu 22.04 and anything newer); the graphics drivers come from the computer it runs on.
`FORCE=1` builds libmpv again, `CLEAN=1` rebuilds the app from nothing, and `bash tools/build_appimage.sh c` runs just one step (a Qt and libraries, b libmpv, c the app, d the AppImage). `tools/make_appimage.sh` is the packer step d uses.

## Debug mode

The stutter checks (window hold-up watcher, `screen:`/`gpu:`/`drawing:`/`playback:`/`memory:` log lines, slow mpv call timing, timing the graphics chip on every picture) are off by default because they cost a little all the time. Turn them on with `--debug`, `ARMCHAIR_DEBUG=1`, or an empty file `~/.cache/armchairiptv/debug`. Debug mode also shows the key-hint strip at the bottom of the TV screen and logs every 300th picture drawn. Freeze reports (`FROZEN:`) and stall lines are always on.
