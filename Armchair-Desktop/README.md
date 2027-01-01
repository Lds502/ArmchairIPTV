# ArmchairIPTV for Linux and Windows

The desktop app: one C++ code base using Qt 6 / QML and libmpv, built for Linux (also as an AppImage) and Windows 10/11. [`CODE-MAP.md`](CODE-MAP.md) explains how the code is laid out.
To get the source: `git clone https://github.com/Lds502/ArmchairIPTV.git`, then work in this folder, `Armchair-Desktop`.

Start options (both systems):

| Option | What it does |
|---|---|
| `--windowed` | a window instead of full screen |
| `--demo` | a made-up provider, see Demo mode below |
| `--debug` | switches on the extra playback and stutter logging, see Debug mode below |

# Linux

## Build from source

**What you need**

- Qt **6.5 or newer**: the base, declarative (Quick/QML), SVG and DBus parts, plus the Wayland plugin if you use Wayland.
- libmpv with its development files, PCRE2, zlib.
- CMake 3.21 or newer, pkg-config and a C++17 compiler (GCC or Clang). Ninja is optional but quicker.

Install them with your package manager:

```
# Arch, CachyOS, Manjaro
sudo pacman -S --needed qt6-base qt6-declarative qt6-svg qt6-wayland mpv pcre2 zlib cmake gcc pkgconf ninja

# Fedora
sudo dnf install qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg-devel qt6-qtwayland mpv-devel pcre2-devel zlib-devel cmake gcc-c++ pkgconf ninja-build

# Debian, Ubuntu (a release that has Qt 6.5 or newer)
sudo apt install qt6-base-dev qt6-declarative-dev qt6-svg-dev qt6-wayland libmpv-dev libpcre2-dev zlib1g-dev cmake g++ pkg-config ninja-build libgl-dev qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-effects
```

Check your Qt version with `qmake6 -query QT_VERSION`. Ubuntu 22.04 and 24.04 and Debian 12 ship Qt older than 6.5, so on those use the AppImage build below, which builds its own Qt.

**Build and run** (from this folder)

```
cmake -S . -B build -G Ninja -DARMCHAIR_APP=ON
cmake --build build -j
build/armchairiptv
```

Leave out `-G Ninja` if you did not install Ninja. The build is a Release build unless you say otherwise, and the first one takes a few minutes.

**Tests**

The data core is tested without Qt. After building, run `ctest --test-dir build --output-on-failure`.

**If it does not build**

- *"Could not find Qt6"*: your Qt is missing a part or is older than 6.5. Install the missing package, or point CMake at your Qt with `-DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/gcc_64`.
- *"Package mpv was not found"*: install the libmpv development package (`libmpv-dev` or `mpv-devel`).
- *The window opens but the screens are blank or QML errors appear in the terminal*: a Qt QML module is missing. On Debian and Ubuntu that is one of the `qml6-module-*` packages listed above.

## Where your files are on Linux

- Settings are read from dopeIPTV's own settings, so playlists are shared with it. The folder name is `ARMCHAIR_ORG` (default `dopeiptv`). Check what yours is called with `ls ~/.config | grep -i dope`; if it differs, run with `ARMCHAIR_ORG=<name>`.
- Everything else the app writes (the log `armchair.log`, guide and playlist caches, pictures, sounds, shader cache) is in `~/.cache/armchairiptv/` (or `$XDG_CACHE_HOME/armchairiptv/`).

## AppImage

An AppImage bundles Qt, libmpv and ffmpeg in one file, so it runs on other computers without installing anything. It is built inside an Ubuntu 22.04 system, so it runs on that and anything newer. This is also the way to build on a distribution whose own Qt is too old.

**What you need**: `bash`, `curl`, plenty of free disk space (several GB), an internet connection, and either `bubblewrap` (no sudo needed) or `systemd-nspawn` with sudo. The script makes the Ubuntu system itself, in `~/.cache/armchair-jammy`, so nothing else has to be installed.

From this folder:

```
bash tools/build_appimage.sh
```

The first run downloads about 1 GB and builds Qt's libraries and libmpv, which takes about half an hour. Later runs only rebuild the app and take a minute or two.
The result is `ArmchairIPTV-x86_64.AppImage`, in the folder that contains this one. Make it executable with `chmod +x` and run it.

| Command | What it does |
|---|---|
| `FORCE=1 bash tools/build_appimage.sh` | builds Qt's setup and libmpv again, to pick up newer versions |
| `CLEAN=1 bash tools/build_appimage.sh` | rebuilds the app from nothing |
| `bash tools/build_appimage.sh c` | runs one step only: `a` Qt and libraries, `b` libmpv, `c` the app, `d` the AppImage |

The graphics drivers are not packed. The AppImage uses the ones on the computer it runs on.

# Windows

## Build

**What you need**

- Windows 10 version 1903 or newer, or Windows 11, 64-bit.
- [MSYS2](https://www.msys2.org). Use the installer and keep the default folder, `C:\msys64`.
- Optional: [Inno Setup 6](https://jrsoftware.org/isinfo.php), if you also want a `setup.exe` installer. Install it before you build.

**Steps**

1. Open **MSYS2 UCRT64** from the Start menu. It must be the one called UCRT64, not "MSYS" or "MINGW64".
2. Update MSYS2 once with `pacman -Syu`. It may ask you to close the window. Open UCRT64 again and run `pacman -Syu` a second time.
3. Go to the source folder. Drives appear as `/c/`, `/d/` and so on, for example `cd /c/Users/you/ArmchairIPTV/Armchair-Desktop`. A folder name with spaces needs quotes.
4. Run `bash tools/build_windows.sh`.

The first run installs the compiler, Qt, libmpv and the other libraries with pacman, which takes 10 to 20 minutes and a few GB of disk. Later runs only rebuild the app.

**Result**, in `dist\`:

- `ArmchairIPTV\armchairiptv.exe`: double-click to run. The whole folder is the program, so you can copy it anywhere.
- `ArmchairIPTV-windows-x64.zip`: the same folder, zipped.
- `ArmchairIPTV-<version>-setup.exe`: the installer, only if Inno Setup was installed.

`CLEAN=1 bash tools/build_windows.sh` rebuilds from nothing. Windows SmartScreen says "unknown publisher" for an unsigned program: choose More info, then Run anyway.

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

## Demo mode

`build/armchairiptv --demo --windowed` opens a made-up provider: 24 invented channels in six groups with a week of guide (three days of catch-up), 36 films and 15 shows with posters, plots, cast, seasons and episodes. Nothing in it is a real channel, programme, film or picture, so it is safe to photograph for the README. It needs no account and leaves your own playlists alone.

- The pictures are the files in `demo/art/`. The program finds them beside itself, in the source folder the build was made from, or in the folder named by `ARMCHAIR_DEMO_ART`. Without them the demo still works, with no artwork.
- Playing opens public test streams (Big Buck Bunny, Sintel and others), so it needs the internet. Every channel, film and episode plays one of them.
- The guide moves with the clock: there is always a programme on now, with the next few after it, and three days back for catch-up.
- To change the content, edit the tables at the top of `tools/make_demo.py` and run `python3 tools/make_demo.py` (needs Pillow). It rewrites `demo/art/` and `core/demo_data.h`.
- Screenshots: switch the theme, layout and poster size in Settings first. A `--windowed` window is whatever size you drag it to; for 1920x1080 shots drag it to the full screen size or use your desktop's screenshot tool.

## Raspberry Pi (64-bit ARM)

`tools/build_appimage.sh` also builds on a 64-bit ARM computer: it picks `aarch64` by itself and makes `ArmchairIPTV-aarch64.AppImage` (the release workflow calls it `ArmchairIPTV-linux-aarch64.AppImage`). In the release workflow it is the `linux-arm` job, which runs on GitHub's ARM runner and is allowed to fail without stopping the release.
The ARM build is made on Ubuntu 24.04 (Qt's official ARM downloads need glibc 2.38), so the AppImage needs glibc 2.39 or newer: Raspberry Pi OS "Trixie" or newer, not the older Bookworm. Not tried on a real Pi. Known gaps: video is decoded in software (the hardware decoders of the Pi, `v4l2m2m`, are not set up yet), and the NVIDIA code is left out on ARM.

## Updates

The app asks GitHub once a day, a few seconds after it starts, whether a newer release is out (Settings > System > Look for updates switches that off; Check for updates now asks at once). If there is one it shows what is new and asks. On Yes it downloads the file, checks it against the release's `SHA256SUMS` and installs it:

- an AppImage replaces its own file (it needs the folder to be writable) and starts again;
- the Windows installer is run quietly with `/SILENT` and starts the app again; the zip version has no installer to run;
- a build from source only gets the release page.

It never offers an update while a channel is playing (a notice appears instead), and not while a recording is running. The check and the download code are in `core/update.h` (tested by `tests/test_update.cpp`) and `qt/backend/update.inc`, and the release workflow adds the `SHA256SUMS` file.

## Debug mode

The stutter checks (window hold-up watcher, `screen:`/`gpu:`/`drawing:`/`playback:`/`memory:` log lines, slow mpv call timing, timing the graphics chip on every picture) are off by default because they cost a little all the time. Turn them on with `--debug`, `ARMCHAIR_DEBUG=1`, or an empty file named `debug` in the app's folder (`~/.cache/armchairiptv/` on Linux, `%LOCALAPPDATA%\ArmchairIPTV\` on Windows, which also works for a program started from a shortcut). Debug mode also shows the key-hint strip at the bottom of the TV screen and logs every 300th picture drawn. Freeze reports (`FROZEN:`) and stall lines are always on.
