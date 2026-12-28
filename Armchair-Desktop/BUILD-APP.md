# Building and running the Linux app

This is the short version. The full steps, with package lists for Arch, Fedora and Debian/Ubuntu, are in the main README under Building.
The same C++ code builds for Windows, see `BUILD-WINDOWS.md`.

## Build from source

You need Qt 6.5 or newer (base, declarative, svg, DBus), libmpv, PCRE2, zlib, CMake 3.21 or newer, pkg-config and a C++17 compiler.
On Arch or CachyOS:

    sudo pacman -S --needed qt6-base qt6-declarative qt6-svg qt6-wayland mpv pcre2 zlib cmake gcc pkgconf ninja

Then, from this folder:

    cmake -S . -B build -G Ninja -DARMCHAIR_APP=ON
    cmake --build build -j
    build/armchairiptv

Leave out `-G Ninja` if you do not have Ninja. If the build stops, the first error line says what is missing; the usual causes are a Qt older than 6.5 or a missing libmpv development package.
Run the tests with `ctest --test-dir build --output-on-failure`.

Start options: `--windowed` (a window instead of full screen), `--demo` (a made-up provider, see below) and `--debug` (see Debug mode).

## Where your files are

- Settings are read from dopeIPTV's own settings, so playlists are shared with it. The folder name is `ARMCHAIR_ORG` (default `dopeiptv`). Check what yours is called with `ls ~/.config | grep -i dope`; if it differs, run with `ARMCHAIR_ORG=<name>`.
- Everything else the app writes (the log `armchair.log`, guide and playlist caches, pictures, sounds, shader cache) is in `~/.cache/armchairiptv/` (or `$XDG_CACHE_HOME/armchairiptv/`).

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
