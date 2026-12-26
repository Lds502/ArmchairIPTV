# ArmchairIPTV

A 10-foot IPTV player for the sofa: big text, remote-control and keyboard navigation, live TV with a full guide, films and shows, recording, and playback through mpv.
One app on three platforms, kept at feature parity:

| Platform | Folder | Built with |
|---|---|---|
| Linux (AppImage) | [`desktop/`](desktop) | C++, Qt 6 / QML, libmpv |
| Windows 10/11 | [`desktop/`](desktop) | the same C++ code, built with MSYS2 |
| Android TV, Fire TV and phones/tablets | [`android/`](android) | Kotlin, Jetpack Compose, Media3 |

## Disclaimer

**ArmchairIPTV does not provide any content.** It contains no channels, playlists, streams, films, shows, programme guides or subscriptions, and it does not tell you where to find any.
It is a player: you give it a playlist or an account from a service you already have (an M3U link or file, an Xtream-style login, a Stalker portal, or a home TV box such as Enigma2, TVHeadend or HDHomeRun), and it shows what that service provides.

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

**Films and shows**
- Poster grids or lists, details, cast and trailers, episodes by season, "Continue watching", and recommendations based on what you watch.
- Optional [TMDB](https://www.themoviedb.org) details, pictures and ratings with your own API key. You choose which source wins when TMDB and the provider disagree.
- Playlists and favourites are kept on the device, with a "Private viewing" mode that leaves no history.

**Playback**
- mpv does the playing, with hardware decoding (VA-API, NVDEC or Direct3D 11 where the system supports it), software as a fallback, and a Hardware (copy) mode.
- Audio, video and subtitle menus; preferred audio and subtitle languages; volume levelling, dialogue boost for 5.1 to stereo, surround pick and pass-through.
- Subtitle font, size, position, colour and background box.
- Aspect ratio, deinterlacing, HDR tone-mapping, and (on Linux) matching the screen's refresh rate to the video.
- Network buffer and automatic reconnect for live streams.

**Sources**
- M3U links and files, Xtream-style accounts, Stalker portals, and home TV boxes (Enigma2, TVHeadend, HDHomeRun).
- Several playlists, a library check, a UDP proxy and a choice of identity ("user agent") for providers that need one.

**Look and use**
- Built for a remote or keyboard from the couch: an icon rail that opens to text, big type and one-key actions. The Android version also has a touch interface for phones and tablets.
- Themes, accent colours, a fully custom theme, font and corner styles, menu and preview sizes, and light mode.
- Export and import of settings, and two resets in Settings > System: "Reset all settings" and "Reset everything".
- Debug mode for tracking down playback problems (see the notes in `desktop/` and `android/`).

Some settings exist on one platform only: for example refresh-rate matching is Linux-only for now.

## Screenshots

<!--
Add your own pictures to docs/screenshots/ and uncomment this block. The suggested set, in this order:
  live-tv.png      the channel list with the corner preview
  guide.png        the full programme guide
  films.png        a poster grid
  film-details.png a film's details screen
  player.png       the playback controls over video
  settings.png     the settings page
  android-tv.png   the Android TV version

| | |
|---|---|
| ![Live TV](docs/screenshots/live-tv.png) | ![Guide](docs/screenshots/guide.png) |
| ![Films](docs/screenshots/films.png) | ![Film details](docs/screenshots/film-details.png) |
| ![Player](docs/screenshots/player.png) | ![Settings](docs/screenshots/settings.png) |
-->

*Screenshots to be added.*

## Downloads

Releases are on the [Releases page](../../releases): a Linux AppImage, a Windows installer and zip, and an Android APK.
Windows will say "unknown publisher" because the program is not code-signed: choose More info > Run anyway.

## History

ArmchairIPTV began as a fork of **dopeIPTV**, an open-source desktop IPTV app written in Python and PyQt6 ([github.com/slimture/dopeIPTV](https://github.com/slimture/dopeIPTV), GPL-3.0-or-later).
The first step was a small experiment on top of dopeIPTV's Xtream client: a grid that could be moved around with the keyboard or a Bluetooth remote, playing through mpv on a Linux media PC.
That grew into a new 10-foot interface (icon rail, full guide, films and shows, themes, embedded video with TV-style controls) and was given its own name.

From there the project went four ways:

1. **Android TV / Fire TV.** A native Kotlin rewrite, made to look and behave like the Linux app, then extended with a phone and tablet touch interface in the same APK (it picks TV or touch by itself, with a manual override).
2. **Windows.** The Linux code was ported to build with MSYS2, with Windows versions of the keep-awake, start-with-Windows and recording-folder pieces.
3. **A rewrite in C++.** The Python application used too much memory, so everything behind the interface was rewritten in C++ while the QML screens were kept. The data core (`desktop/core/`) was checked against the Python code it replaced, with differential tests over thousands of generated cases, and the Python version has since been dropped.
4. **A packaged AppImage.** The Linux build bundles Qt, libmpv and ffmpeg and is built on Ubuntu 22.04, so it runs on older systems as well as newer ones.

The settings and playlist files still follow dopeIPTV's folder and registry names, so playlists can be shared with it.

## Building

Each app has its own, more detailed notes inside its folder: [`desktop/BUILD-APP.md`](desktop/BUILD-APP.md), [`desktop/BUILD-WINDOWS.md`](desktop/BUILD-WINDOWS.md) and [`android/README.md`](android/README.md).
[`desktop/CODE-MAP.md`](desktop/CODE-MAP.md) explains how the code is laid out.

### Linux (AppImage)

You need `bash`, plus either `bubblewrap` (no sudo) or `systemd-nspawn` with sudo, and an internet connection. The build runs inside an Ubuntu 22.04 system that the script sets up for you, so nothing else has to be installed.

```
cd desktop
bash tools/build_appimage.sh
```

The first run downloads and builds Qt and libmpv and takes about half an hour; later runs take a minute or two.
The result is `ArmchairIPTV-cpp-x86_64.AppImage`, next to the source folder.
`FORCE=1` builds libmpv again and `CLEAN=1` rebuilds the app from nothing.

To build against your own system's Qt and mpv instead (for development), on Arch or CachyOS:

```
sudo pacman -S --needed qt6-base qt6-declarative qt6-svg mpv pcre2 zlib cmake gcc pkgconf
cd desktop
cmake -S . -B build -DARMCHAIR_APP=ON
cmake --build build -j
build/armchairiptv --demo --windowed
```

The data core builds without Qt, and its tests run with `-DARMCHAIR_TESTS=ON` and `ctest`.

### Windows

You need Windows 10 or 11 (64-bit) and [MSYS2](https://www.msys2.org). [Inno Setup 6](https://jrsoftware.org/isinfo.php) is optional, for the installer.

1. Open **MSYS2 UCRT64** (not "MSYS" or "MINGW64") and run `pacman -Syu`, twice if it asks you to restart.
2. Go to the source folder, for example `cd /c/Users/you/ArmchairIPTV/desktop`.
3. Run `bash tools/build_windows.sh`.

The first run installs the compiler, Qt and libmpv (10 to 20 minutes). The result is in `desktop/dist/`: the program folder, `ArmchairIPTV-windows-x64.zip`, and the setup program if Inno Setup is installed.

### Android

You need Android Studio (or a JDK and Gradle 8.7) and the Android SDK (compile SDK 35; the app runs on Android 5.1 and newer, so older Fire Sticks work).

```
cd android
./gradlew assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

For a release APK, create a signing key and a `keystore.properties` file next to `settings.gradle.kts`:

```
storeFile=armchair-release.jks
storePassword=...
keyAlias=...
keyPassword=...
```

then run `./gradlew assembleRelease`. Without that file the release build is signed with the debug key and will not update an app signed with your own key.
**Keep the key file and its passwords safe and backed up, and never commit them** (both are in `.gitignore`). If the key is lost, new versions cannot be installed over the old app.

### Automatic builds

The workflow in `.github/workflows/release.yml` builds all three apps. A manual run is only a test, and its files are under the run's Artifacts.
Pushing a tag such as `v0.9.0` (it must match the version in both apps) makes a draft release with all the files. Add the Android signing key as the repository secrets `KEYSTORE_BASE64`, `KEYSTORE_PASSWORD` and `KEY_ALIAS` first (and `KEY_PASSWORD` if it differs).

## Licence and credits

See [LICENSE](LICENSE) for the licence of this project and [THIRD-PARTY.md](THIRD-PARTY.md) for the software and fonts it uses, including Qt, mpv, ffmpeg, Open Sans and Noto Sans, and for the licences that apply to them.
ArmchairIPTV is a derivative of dopeIPTV and is licensed under the GNU General Public License v3 or later, the same as dopeIPTV. The original project and its author are credited above.
