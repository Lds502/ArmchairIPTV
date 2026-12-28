# ArmchairIPTV for Linux and Windows

The desktop app: one C++ code base using Qt 6 / QML and libmpv, built for Linux (also as an AppImage) and Windows 10/11.
This is the short version of how to build and run it. The full steps, with package lists for Arch, Fedora and Debian/Ubuntu, are in the main README under Building, and `CODE-MAP.md` explains how the code is laid out.

Start options (both systems):

| Option | What it does |
|---|---|
| `--windowed` | a window instead of full screen |
| `--demo` | a made-up provider, see Demo mode below |
| `--debug` | switches on the extra playback and stutter logging, see Debug mode below |

# Linux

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

## Where your files are on Linux

- Settings are read from dopeIPTV's own settings, so playlists are shared with it. The folder name is `ARMCHAIR_ORG` (default `dopeiptv`). Check what yours is called with `ls ~/.config | grep -i dope`; if it differs, run with `ARMCHAIR_ORG=<name>`.
- Everything else the app writes (the log `armchair.log`, guide and playlist caches, pictures, sounds, shader cache) is in `~/.cache/armchairiptv/` (or `$XDG_CACHE_HOME/armchairiptv/`).

## AppImage

`bash tools/build_appimage.sh` makes `ArmchairIPTV-x86_64.AppImage` next to the source folder. It is one script: it sets up an Ubuntu 22.04 system in `~/.cache/armchair-jammy` (needs `bubblewrap`, or `systemd-nspawn` with sudo), builds Qt's libraries and libmpv there the first time (about 30 minutes, about 1 GB of downloads), builds the app and packs it. After the first time it only rebuilds the app (a minute or two).
Qt and the screens go inside; libmpv and ffmpeg go inside too (built for glibc 2.35, so it runs on Ubuntu 22.04 and anything newer); the graphics drivers come from the computer it runs on.
`FORCE=1` builds libmpv again, `CLEAN=1` rebuilds the app from nothing, and `bash tools/build_appimage.sh c` runs just one step (a Qt and libraries, b libmpv, c the app, d the AppImage). `tools/make_appimage.sh` is the packer step d uses.

# Windows

## What you need
- Windows 10 (version 1903 or newer) or Windows 11, 64-bit.
- [MSYS2](https://www.msys2.org) (the installer; default folder `C:\msys64`).
- Optional: [Inno Setup 6](https://jrsoftware.org/isinfo.php), if you also want a `setup.exe` rather than just a folder and a zip.

## Build
1. Start **MSYS2 UCRT64** from the Start menu (the one with the UCRT64 name, not "MSYS" or "MINGW64").
2. Update once: `pacman -Syu` (it may ask you to close the window and start it again; do, then run `pacman -Syu` again).
3. Go to the source folder (a drive appears as `/c/`, `/d/`), for example `cd /c/Users/you/ArmchairIPTV/Armchair-Desktop`.
4. `bash tools/build_windows.sh`

The first run installs the compiler, Qt and libmpv (10 to 20 minutes). The result:

- `dist/ArmchairIPTV/armchairiptv.exe`: double-click to run; the whole folder is the program (copy it anywhere).
- `dist/ArmchairIPTV-windows-x64.zip`: the same folder zipped.
- `dist/ArmchairIPTV-<version>-setup.exe`: only when Inno Setup is installed.

`CLEAN=1 bash tools/build_windows.sh` rebuilds from nothing.

## Where your files are on Windows
- Settings: the registry, `HKEY_CURRENT_USER\Software\dopeiptv` (the same place dopeIPTV on Windows keeps them).
- Log: `%LOCALAPPDATA%\ArmchairIPTV\armchair.log` (a line `---- start ----` begins each run).
- Debug mode: see the section below.
- Everything else the app writes (guide, lists, pictures, shader cache, sounds, YouTube cookies file) is in the same folder, `%LOCALAPPDATA%\ArmchairIPTV\`. Files from older builds (`%LOCALAPPDATA%\armchair\`, `armchair.log`) are moved there on the first start.
- Recordings: `Videos\Recordings` in your user folder, unless you choose another folder in Settings.

## What works differently from Linux
- Hardware decoding: Hardware = mpv's `auto-safe`, which here is Direct3D 11 with a copy (the MSYS2 mpv's NVDEC does not work with the OpenGL drawing: tried, it fell to software), Hardware (copy) = `d3d11va-copy`, Software = `no`.
  The log says which one is in use ("hwdec-current").
- Menu sounds, matching the screen's refresh rate to the video, and the graphics-card monitor line in the log are Linux-only for now.
- Kept awake while open (no screen saver, no sleep), start with Windows (Settings > System), drives in the recording-folder browser and VPN detection (for the Nerd kill-switch options)
  have Windows versions.
- File names are UTF-8 (the program's manifest asks Windows for it), so a user folder with accents works. Needs Windows 10 version 1903 or newer.
- The guide's small corner preview needs Qt Multimedia and is left out (as in the AppImage).
- An unsigned program makes Windows SmartScreen say "unknown publisher": More info > Run anyway.

# Both systems

## Demo mode (for screenshots)

`build/armchairiptv --demo --windowed` opens a made-up provider: 24 invented channels in six groups with a week of guide (three days of catch-up), 36 films and 15 shows with posters, plots, cast, seasons and episodes. Nothing in it is a real channel, programme, film or picture, so it is safe to photograph for the README. It needs no account and leaves your own playlists alone.

- The pictures are the files in `demo/art/`. The program finds them beside itself, in the source folder the build was made from, or in the folder named by `ARMCHAIR_DEMO_ART`. Without them the demo still works, with no artwork.
- Playing opens public test streams (Big Buck Bunny, Sintel and others), so it needs the internet. Every channel, film and episode plays one of them.
- The guide moves with the clock: there is always a programme on now, with the next few after it, and three days back for catch-up.
- To change the content, edit the tables at the top of `tools/make_demo.py` and run `python3 tools/make_demo.py` (needs Pillow). It rewrites `demo/art/` and `core/demo_data.h`.
- Screenshots: switch the theme, layout and poster size in Settings first. A `--windowed` window is whatever size you drag it to; for 1920x1080 shots drag it to the full screen size or use your desktop's screenshot tool.

## Debug mode

The stutter checks (window hold-up watcher, `screen:`/`gpu:`/`drawing:`/`playback:`/`memory:` log lines, slow mpv call timing, timing the graphics chip on every picture) are off by default because they cost a little all the time. Turn them on with `--debug`, `ARMCHAIR_DEBUG=1`, or an empty file named `debug` in the app's folder (`~/.cache/armchairiptv/` on Linux, `%LOCALAPPDATA%\ArmchairIPTV\` on Windows, which also works for a program started from a shortcut). Debug mode also shows the key-hint strip at the bottom of the TV screen and logs every 300th picture drawn. Freeze reports (`FROZEN:`) and stall lines are always on.
