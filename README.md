<p align="center">
  <img src="docs/logo.png" alt="ArmchairIPTV" width="420">
</p>

ArmchairIPTV is an IPTV player for Linux, Windows and Android, made primarily for a TV interface that you use from your sofa: big text, remote-control and keyboard navigation, live TV with a full programme guide, films and shows, recording, and playback through mpv (Linux and Windows) or Media3 (Android).
One app on three platforms, kept at feature parity:

| Platform | Folder | Built with |
|---|---|---|
| Linux | [`Armchair-Desktop/`](Armchair-Desktop) | C++, Qt 6 / QML, libmpv (also as an AppImage) |
| Windows 10/11 | [`Armchair-Desktop/`](Armchair-Desktop) | the same C++ code, built with MSYS2 |
| Android TV, Fire TV and phones/tablets | [`Armchair-Android/`](Armchair-Android) | Kotlin, Jetpack Compose, Media3 |

## History

ArmchairIPTV began as a fork of **dopeIPTV**, an open-source desktop IPTV app written in Python and PyQt6 ([github.com/slimture/dopeIPTV](https://github.com/slimture/dopeIPTV), GPL-3.0).
It started as a small experiment on top of dopeIPTV's Xtream client: a grid you could move around with the keyboard or a Bluetooth remote, playing through mpv on a Linux media PC.
That grew into a full 10-foot interface, with an icon rail, a programme guide, films and shows, themes and TV-style playback controls, and it was given a name of its own.

Since then it has been rebuilt:

- **Linux and Windows:** the whole app has been rewritten in C++ with Qt 6 and libmpv, for a much smaller memory footprint than the original Python version. The data core was checked against the code it replaced with thousands of generated test cases, and the Python version has since been dropped.
- **Android:** built from the ground up in Kotlin and Jetpack Compose, to look and behave like the desktop app. It has a TV interface for Android TV and Fire TV and a touch interface for phones and tablets, both in the same app. It picks the right one by itself, and you can change it by hand.

The settings and playlist files still follow dopeIPTV's folder and registry names, so playlists can be shared with it.

## Disclaimer

> **Alpha software.** ArmchairIPTV is still in early development, so expect bugs, rough edges and changes between versions. Please report problems on the Issues page.

**ArmchairIPTV does not provide any content.** It contains no channels, playlists, streams, films, shows, programme guides or subscriptions, and it does not tell you where to find any.
It is a player: you need to have your own playlist or an account from a service you already have (an M3U link or file, an Xtream-style login, a Stalker portal, or a home TV box such as Enigma2, TVHeadend or HDHomeRun), and it shows what that service provides.

- You are responsible for the content you load and for having the right to watch, and where applicable record, it.
- The authors have no connection with any IPTV provider, and do not endorse, supply, host or check any.
- Film and show information, pictures and ratings come from the provider and, if you add your own key, from [TMDB](https://www.themoviedb.org). *This product uses the TMDB API but is not endorsed or certified by TMDB.*
- The software is provided as it is, without any warranty. See [LICENSE](LICENSE).

## Features

**Live TV**
- Channel groups by country, by content (Sports, Movies…) or the provider's own groups; an "All channels" group; pinned groups; a Favourites group (can be switched off) and your own favourite lists; Recently watched.
- Channel list with logos, channel numbers, now and next, and fast search.
- A full programme guide (XMLTV, from the provider, a home box or extra links you add), with past days kept for catch-up, the week ahead and descriptions.
- Catch-up where the provider offers it, rewind of live channels (optionally kept on disk), and recording to a folder you choose, with a free-space check and a stop-after timer.
- Zapping with the remote or keyboard, the last channel on start, and a corner preview that grows to full screen.
- Your own channel logos: point the app at a folder of pictures named like the channels, to be used instead of the playlist's logos or only where the playlist has none.

**Films and shows**
- Poster grids or lists, details, cast and trailers, episodes by season, "Continue watching", and recommendations based on what you watch.
- Optional [TMDB](https://www.themoviedb.org) details, pictures and ratings with your own API key. You choose which source wins when TMDB and the provider disagree.
- Optional IMDb ratings (off by default) on posters and film pages, from IMDb's own free ratings and title files, downloaded by the app to your device with no web service in between. Titles are matched by name and year on your device, so ratings appear at once; the TMDB option above (if set) is only asked about titles the list can't place, and the answer is remembered.
- Playlists and favourites are kept on the device, with a "Private viewing" mode that leaves no history.

**Playback**
- mpv does the playing, with hardware decoding (VA-API, NVDEC or Direct3D 11 where the system supports it), software as a fallback, and a Hardware (copy) mode.
- Audio, video and subtitle menus; preferred audio and subtitle languages; volume levelling, dialogue boost for 5.1 to stereo, surround pick and pass-through.
- Subtitle font, size, position, colour and background box.
- Aspect ratio, deinterlacing, HDR tone-mapping, and matching the screen's refresh rate to the video (Linux and Android).
- Network buffer and automatic reconnect for live streams.
- **On Android** the same things are done by Media3 (ExoPlayer) instead of mpv: Android's own hardware decoders with an FFmpeg software fallback, the same audio and subtitle menus and preferred languages, volume levelling, surround pick and pass-through, subtitle size, height, colour and background box, aspect ratio, refresh-rate matching, network buffer and automatic reconnect.

**Sources**
- M3U links and files, Xtream-style accounts, Stalker portals, and home TV boxes (Enigma2, TVHeadend, HDHomeRun).
- Several playlists, a library check, a UDP proxy and a choice of identity ("user agent") for providers that need one.

**Look and use**
- Built for a remote or keyboard from the couch: an icon rail that opens to text, big type and one-key actions. The Android version also has a touch interface for phones and tablets.
- Themes, accent colours, a fully custom theme, font and corner styles, menu and preview sizes, and light mode.
- Export and import of settings, and two resets in Settings > System: "Reset all settings" and "Reset everything".
- Update notices: once a day, when it starts, the app asks GitHub whether a newer release is out and offers to install it (Settings > System > Look for updates turns this off).
- Debug mode for tracking down playback problems (see the notes in `Armchair-Desktop/` and `Armchair-Android/`).

Some settings exist on one platform only, so the settings lists differ a little between them.

## Screenshots

Taken in demo mode (`armchairiptv --demo`), which uses invented channels, films and shows.

| | |
|---|---|
| ![Live TV](docs/screenshots/live-tv.png) | ![Guide](docs/screenshots/guide.png) |
| ![Films](docs/screenshots/films.png) | ![Film details](docs/screenshots/film-details.png) |
| ![Shows](docs/screenshots/shows.png) | ![Player](docs/screenshots/player.png) |
| ![Settings](docs/screenshots/settings.png) | |

## Downloads

Releases are on the [Releases page](../../releases): a Linux AppImage (Intel/AMD), a Linux AppImage for the Raspberry Pi (`ArmchairIPTV-linux-aarch64.AppImage`), a Windows installer and zip, and an Android APK.
**Raspberry Pi.** The `aarch64` AppImage is for a Pi 4 or Pi 5 running a 64-bit system with a recent glibc (2.39 or newer): Raspberry Pi OS 64-bit based on Debian 13 "Trixie" or newer, or Ubuntu 24.04 or newer. It will not start on the older Bookworm-based Raspberry Pi OS. It is new and has not been tried on real hardware yet, so expect rough edges; please report what you see. Video is decoded in software for now, which is fine for most SD and 720p channels but may drop frames on 1080p. Make it executable (`chmod +x`) and run it. It is an extra in each release: if the ARM build fails, the release goes out without it.

Windows will say "unknown publisher" because the program is not code-signed: choose More info > Run anyway.

**Updates.** Once a day, when the app starts, it asks GitHub's releases list whether a newer version is out (nothing else is sent, and Settings > System > Look for updates switches it off). If there is one, it says so and asks. On Yes it downloads the file, checks it against the release's `SHA256SUMS` list and installs it:

- **Linux AppImage (Intel/AMD or Raspberry Pi):** replaces its own file and starts again. A copy built from source, or in a folder you cannot write to, only gets the release page.
- **Windows installer:** runs the installer quietly and starts the app again. The zip version only gets the release page.
- **Android:** hands the APK to Android's own installer, which asks you to confirm (and, the first time, to allow ArmchairIPTV to install apps). The app closes while it installs.

Pre-releases are offered too, for now. Updating works from the first version that has this feature onwards, so older versions need one manual update first.

## Building

You need the source first:

```
git clone https://github.com/Lds502/ArmchairIPTV.git
cd ArmchairIPTV
```

Linux and Windows are built from [`Armchair-Desktop/`](Armchair-Desktop) and Android from [`Armchair-Android/`](Armchair-Android). They are separate builds, so you only need the part for the system you want.
Builds you make yourself are not signed with the project's keys, which matters only for Android and Windows (see the notes in each section).
More notes are in [`Armchair-Desktop/README.md`](Armchair-Desktop/README.md) (Linux and Windows, demo mode, debug mode) and [`Armchair-Android/README.md`](Armchair-Android/README.md), and [`Armchair-Desktop/CODE-MAP.md`](Armchair-Desktop/CODE-MAP.md) explains how the code is laid out.

### Linux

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

**Build and run**

```
cd Armchair-Desktop
cmake -S . -B build -G Ninja -DARMCHAIR_APP=ON
cmake --build build -j
build/armchairiptv
```

Leave out `-G Ninja` if you did not install Ninja. The build is a Release build unless you say otherwise, and the first one takes a few minutes.

Useful ways to start it:

| Command | What it does |
|---|---|
| `build/armchairiptv --windowed` | opens in a window instead of full screen |
| `build/armchairiptv --demo` | opens a made-up provider (invented channels, guide, films and shows) that needs no account |
| `build/armchairiptv --debug` | switches on the extra playback and stutter logging |

**Tests**

The data core is tested without Qt. After building, run `ctest --test-dir build --output-on-failure`.

**If it does not build**

- *"Could not find Qt6"*: your Qt is missing a part or is older than 6.5. Install the missing package, or point CMake at your Qt with `-DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/gcc_64`.
- *"Package mpv was not found"*: install the libmpv development package (`libmpv-dev` or `mpv-devel`).
- *The window opens but the screens are blank or QML errors appear in the terminal*: a Qt QML module is missing. On Debian and Ubuntu that is one of the `qml6-module-*` packages listed above.

### Linux AppImage

An AppImage bundles Qt, libmpv and ffmpeg in one file, so it runs on other computers without installing anything. It is built inside an Ubuntu 22.04 system, so it runs on that and anything newer. This is also the way to build on a distribution whose own Qt is too old.

**What you need**: `bash`, `curl`, plenty of free disk space (several GB), an internet connection, and either `bubblewrap` (no sudo needed) or `systemd-nspawn` with sudo. The script makes the Ubuntu system itself, in `~/.cache/armchair-jammy`, so nothing else has to be installed.

```
cd Armchair-Desktop
bash tools/build_appimage.sh
```

The first run downloads about 1 GB and builds Qt's libraries and libmpv, which takes about half an hour. Later runs only rebuild the app and take a minute or two.
The result is `ArmchairIPTV-x86_64.AppImage`, in the folder that contains `Armchair-Desktop`. Make it executable with `chmod +x` and run it.

| Command | What it does |
|---|---|
| `FORCE=1 bash tools/build_appimage.sh` | builds Qt's setup and libmpv again, to pick up newer versions |
| `CLEAN=1 bash tools/build_appimage.sh` | rebuilds the app from nothing |
| `bash tools/build_appimage.sh c` | runs one step only: `a` Qt and libraries, `b` libmpv, `c` the app, `d` the AppImage |

The graphics drivers are not packed. The AppImage uses the ones on the computer it runs on.

### Windows

**What you need**

- Windows 10 version 1903 or newer, or Windows 11, 64-bit.
- [MSYS2](https://www.msys2.org). Use the installer and keep the default folder, `C:\msys64`.
- Optional: [Inno Setup 6](https://jrsoftware.org/isinfo.php), if you also want a `setup.exe` installer. Install it before you build.

**Build**

1. Open **MSYS2 UCRT64** from the Start menu. It must be the one called UCRT64, not "MSYS" or "MINGW64".
2. Update MSYS2 once with `pacman -Syu`. It may ask you to close the window. Open UCRT64 again and run `pacman -Syu` a second time.
3. Go to the source folder. Drives appear as `/c/`, `/d/` and so on, for example `cd /c/Users/you/ArmchairIPTV/Armchair-Desktop`. A folder name with spaces needs quotes.
4. Run `bash tools/build_windows.sh`.

The first run installs the compiler, Qt, libmpv and the other libraries with pacman, which takes 10 to 20 minutes and a few GB of disk. Later runs only rebuild the app.

**Result**, in `Armchair-Desktop\dist\`:

- `ArmchairIPTV\armchairiptv.exe`: double-click to run. The whole folder is the program, so you can copy it anywhere.
- `ArmchairIPTV-windows-x64.zip`: the same folder, zipped.
- `ArmchairIPTV-<version>-setup.exe`: the installer, only if Inno Setup was installed.

`CLEAN=1 bash tools/build_windows.sh` rebuilds from nothing. Windows SmartScreen says "unknown publisher" for an unsigned program: choose More info, then Run anyway.

### Android

**What you need**

- [Android Studio](https://developer.android.com/studio) (a recent release), which brings its own JDK and the SDK tools. Or, without Android Studio, a **JDK 17 or 21** and [Gradle 8.7](https://gradle.org/releases/) plus the Android command-line SDK.
- In the SDK Manager: **Android SDK Platform 35** and the current Build-Tools.
- The app runs on Android 5.1 (API 22) and newer, so old Fire Sticks work.

**Build in Android Studio**

1. Choose **Open** and pick the `Armchair-Android` folder, then wait for Gradle to finish syncing. The first sync downloads the libraries.
2. If it complains about the Gradle JVM, go to Settings, Build, Execution, Deployment, Build Tools, Gradle, and set **Gradle JDK** to a 17 or 21 JDK. Gradle 8.7 does not work with newer ones.
3. Open **Build > Select Build Variant** and choose **release**, so you get the smaller, faster build that is meant for a Fire Stick.
4. Choose **Build > Build Bundle(s) / APK(s) > Build APK(s)**. Android Studio shows a link to the folder when it finishes. Or pick a device and press **Run** to install it straight away.

**Build from the command line**

```
cd Armchair-Android
gradle assembleRelease
adb install -r app/build/outputs/apk/release/app-release.apk
```

The release build is smaller and starts quicker than the debug one, because unused code and resources are removed.
To reach a Fire TV with `adb`, turn on ADB debugging in its Developer options, then run `adb connect <the box's address>`.
If you are changing the code and want to test it, `gradle assembleDebug` makes a debug build instead, in `app/build/outputs/apk/debug/app-debug.apk`.

**About signing**: a release build you make yourself is signed with Android's debug key, because you have no key of the project's. It installs fine on a device that does not have the project's APK, but Android will refuse to install it over an APK signed with a different key. Uninstall the other one first, which erases its data.

## Licence and credits

See [LICENSE](LICENSE) for the licence of this project and [THIRD-PARTY.md](THIRD-PARTY.md) for the software and fonts it uses, including Qt, mpv, ffmpeg, Open Sans and Noto Sans, and for the licences that apply to them.
ArmchairIPTV is a derivative of dopeIPTV and is licensed under the GNU General Public License version 3, the same as dopeIPTV. The original project and its author are credited above.
