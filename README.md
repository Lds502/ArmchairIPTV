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

Releases are on the [Releases page](../../releases): a Linux AppImage, a Windows installer and zip, and an Android APK.
Windows will say "unknown publisher" because the program is not code-signed: choose More info > Run anyway.

## Building

Each app has its own, more detailed notes inside its folder: [`Armchair-Desktop/BUILD-APP.md`](Armchair-Desktop/BUILD-APP.md), [`Armchair-Desktop/BUILD-WINDOWS.md`](Armchair-Desktop/BUILD-WINDOWS.md) and [`Armchair-Android/README.md`](Armchair-Android/README.md).
[`Armchair-Desktop/CODE-MAP.md`](Armchair-Desktop/CODE-MAP.md) explains how the code is laid out.

### Linux

Build it from source against your system's Qt 6 and mpv. On Arch or CachyOS:

```
sudo pacman -S --needed qt6-base qt6-declarative qt6-svg mpv pcre2 zlib cmake gcc pkgconf
cd Armchair-Desktop
cmake -S . -B build -DARMCHAIR_APP=ON
cmake --build build -j
build/armchairiptv
```

Other distributions need the same things from their own packages: Qt 6 (base, declarative and svg), libmpv, PCRE2, zlib, CMake and a C++17 compiler.
`build/armchairiptv --demo --windowed` opens a made-up provider with invented channels, guide, films and shows, which needs no account.
The data core builds without Qt, and its tests run with `-DARMCHAIR_TESTS=ON` and `ctest`.

### Linux AppImage

An AppImage bundles Qt, libmpv and ffmpeg so it runs on other computers, and is built on Ubuntu 22.04 so it runs on that and anything newer.
You need `bash`, plus either `bubblewrap` (no sudo) or `systemd-nspawn` with sudo, and an internet connection. The script sets up the Ubuntu system itself, so nothing else has to be installed.

```
cd Armchair-Desktop
bash tools/build_appimage.sh
```

The first run downloads and builds Qt and libmpv and takes about half an hour; later runs take a minute or two.
The result is `ArmchairIPTV-x86_64.AppImage`, next to the source folder.
`FORCE=1` builds libmpv again and `CLEAN=1` rebuilds the app from nothing.

### Windows

You need Windows 10 or 11 (64-bit) and [MSYS2](https://www.msys2.org). [Inno Setup 6](https://jrsoftware.org/isinfo.php) is optional, for the installer.

1. Open **MSYS2 UCRT64** (not "MSYS" or "MINGW64") and run `pacman -Syu`, twice if it asks you to restart.
2. Go to the source folder, for example `cd /c/Users/you/ArmchairIPTV/Armchair-Desktop`.
3. Run `bash tools/build_windows.sh`.

The first run installs the compiler, Qt and libmpv (10 to 20 minutes). The result is in `Armchair-Desktop/dist/`: the program folder, `ArmchairIPTV-windows-x64.zip`, and the setup program if Inno Setup is installed.

### Android

You need Android Studio (or a JDK and Gradle 8.7) and the Android SDK (compile SDK 35). The app runs on Android 5.1 and newer, so older Fire Sticks work.

```
cd Armchair-Android
./gradlew assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

For a release build, run `./gradlew assembleRelease`. A build you make yourself is not signed with the project's key.

## Licence and credits

See [LICENSE](LICENSE) for the licence of this project and [THIRD-PARTY.md](THIRD-PARTY.md) for the software and fonts it uses, including Qt, mpv, ffmpeg, Open Sans and Noto Sans, and for the licences that apply to them.
ArmchairIPTV is a derivative of dopeIPTV and is licensed under the GNU General Public License version 3, the same as dopeIPTV. The original project and its author are credited above.
