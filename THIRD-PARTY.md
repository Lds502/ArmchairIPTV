# Third-party software and fonts

ArmchairIPTV is built on the work of many other projects. This file lists what the released builds contain or are built with, and the licence each one is used under.
The full licence text of each project is available from the project itself, and is included in the files you download where that project's licence asks for it.

> **Draft.** This list was put together from the project's build scripts and dependency files. Before each release, check it against the exact versions that were built. Where a line says "check", the answer depends on how that build was made.
> It is not legal advice.

## ArmchairIPTV and dopeIPTV

- **ArmchairIPTV** is licensed as stated in [LICENSE](LICENSE): the GNU General Public License version 3, the same as dopeIPTV.
- **dopeIPTV** ([github.com/slimture/dopeIPTV](https://github.com/slimture/dopeIPTV), by the GitHub user *slimture*) is licensed under the **GNU General Public License, version 3 (GPL-3.0)**; its repository carries the standard, unmodified licence text, with no project-specific copyright line. ArmchairIPTV began as a fork of it and still reads and writes the same settings and playlist files, and its C++ core was ported from dopeIPTV's Python code. ArmchairIPTV is therefore a derivative work and is distributed under the same licence. Any copyright and licence notices in dopeIPTV's source files are kept.

## Linux AppImage and Windows build

| Component | Used for | Licence |
|---|---|---|
| [Qt 6](https://www.qt.io) (the official open-source build, 6.8 series on Linux) | the window, the screens, networking | LGPL-3.0 (also offered under GPL). Modules in the AppImage: Core, Gui, Qml (with the Models and WorkerScript QML modules), Quick (with Window and Effects), Network, OpenGL, Svg, DBus, and the Wayland client and X11 (xcb) platform libraries. Plugins packed in the AppImage: the X11 (xcb) and Wayland platform plugins, JPEG, GIF, ICO and SVG image formats, the SVG icon engine and the TLS backends. Qt's own binaries include third-party code (for example image, font and text-layout libraries) under their own licences, listed in Qt's third-party attributions. The Windows build uses the MSYS2 Qt package |
| [mpv](https://mpv.io) (as a library, libmpv) | video and audio playback | GPL-2.0-or-later, or LGPL-2.1-or-later if built without its GPL parts (check the build flags) |
| [FFmpeg](https://ffmpeg.org) | decoding and demuxing | FFmpeg itself is LGPL-2.1-or-later, and the optional GPL parts are GPL-2.0-or-later. The Linux build uses the "gpl" shared build from [BtbN/FFmpeg-Builds](https://github.com/BtbN/FFmpeg-Builds), which is built with those GPL parts on, so the FFmpeg libraries in the AppImage are used under the GPL (version 3 in that build; check the build's own licence file). The Windows build uses MSYS2's package. (BtbN's build scripts are MIT-licensed, but they are not shipped.) |
| [libplacebo](https://code.videolan.org/videolan/libplacebo) | video rendering used by mpv | LGPL-2.1-or-later |
| [libass](https://github.com/libass/libass) | subtitle drawing | ISC |
| [libva](https://github.com/intel/libva) | VA-API hardware decoding (Linux) | MIT |
| [libdrm](https://gitlab.freedesktop.org/mesa/drm) | graphics device access (Linux) | MIT |
| [libdisplay-info](https://gitlab.freedesktop.org/emersion/libdisplay-info) | display information (Linux) | MIT |
| [nv-codec-headers](https://github.com/FFmpeg/nv-codec-headers) | NVIDIA decoding headers (build time only) | MIT |
| [PCRE2](https://github.com/PCRE2Project/pcre2) | pattern matching in names and rules | BSD-3-Clause |
| [zlib](https://zlib.net) | compression | zlib licence |
| [AppImage tools](https://appimage.org): linuxdeploy and appimagetool | packaging (build time only) | MIT |
| [MSYS2](https://www.msys2.org) packages (Qt, mpv, FFmpeg and their libraries) | the Windows build and its DLLs | the licences of the packages above |

Because the builds include GPL-licensed software (mpv and FFmpeg, as built), the builds as a whole are distributed under terms that allow you to receive the source.
The source of this project is in the repository. The source of each library is available from its project, and the exact versions can be found from the build scripts in `desktop/tools/build_appimage.sh`.
GPL-3.0 for this project is compatible with the GPL components above, because mpv and FFmpeg are both "version 2 or later" and so can be used under version 3.

### Other libraries packed in the AppImage

These came from listing the libraries inside the Linux AppImage. The licences are the usual ones for each library, written from general knowledge and not read from the packages' own copyright files. If you need certainty, check each against `/usr/share/doc/<package>/copyright` in the build system.

| Library | Used by | Usual licence |
|---|---|---|
| LuaJIT (`libluajit`) | mpv's scripting | MIT |
| Little CMS (`liblcms2`) | colour management | MIT |
| uchardet | text encoding detection (subtitles) | MPL-1.1, GPL-2.0+ or LGPL-2.1+ (tri-licensed) |
| FLAC, Ogg, Vorbis, Opus (`libFLAC`, `libogg`, `libvorbis`, `libvorbisenc`, `libopus`) | audio decoding | BSD-3-Clause |
| libsndfile | audio files | LGPL-2.1-or-later |
| GLib (`libglib`, `libgthread`), libgcrypt, libsystemd, libasyncns, libapparmor, libkeyutils | system support for Qt and the audio libraries | LGPL-2.1-or-later |
| libdbus-1 | the desktop message bus | AFL-2.1 or GPL-2.0-or-later |
| MIT Kerberos libraries (`libkrb5`, `libgssapi_krb5`, `libk5crypto`, `libkrb5support`) | network authentication support | MIT-style |
| libffi, Brotli (`libbrotlicommon`, `libbrotlidec`) | Qt and GLib support | MIT |
| libbsd, libmd | support libraries | BSD, ISC and public-domain mix |
| libcap, zstd | support libraries | BSD-3-Clause or GPL-2.0 (dual) |
| LZ4, XZ (`liblzma`) | compression | BSD-2-Clause, and 0BSD / public domain |
| ICU 73 (`libicu*`) | Qt text handling | Unicode / ICU licence |
| libjpeg, libpng | pictures | IJG, BSD-3-Clause and zlib terms (libjpeg-turbo); the libpng licence |
| Graphite2 | text shaping | LGPL-2.1-or-later (also offered under GPL and MPL) |
| PCRE and PCRE2 (`libpcre`, `libpcre2-8`) | pattern matching | BSD-3-Clause |
| X11, XCB and xkbcommon libraries (`libX*`, `libxcb*`, `libxkbcommon*`) | window system support | MIT |

OpenSSL is not packed: the Qt TLS backends use the one on the computer.

### Fonts

| Font | Used for | Licence |
|---|---|---|
| [Open Sans](https://fonts.google.com/specimen/Open+Sans) (Regular and Bold, in `Armchair-Desktop/fonts/`) | subtitles | SIL Open Font License 1.1 (`desktop/fonts/OFL.txt`) |

## Android app

| Component | Used for | Licence |
|---|---|---|
| [AndroidX](https://developer.android.com/jetpack/androidx) (Compose, Activity, Lifecycle, RecyclerView, ProfileInstaller) | the interface | Apache-2.0 |
| [Media3 / ExoPlayer](https://github.com/androidx/media) | video and audio playback | Apache-2.0 |
| [NextLib](https://github.com/anilbeesetti/nextlib) (`media3ext`) | software decoding of audio formats such as AC-3, E-AC-3, DTS and TrueHD | Apache-2.0 for NextLib; it includes FFmpeg, normally under LGPL-2.1-or-later (check the version used) |
| [Coil](https://github.com/coil-kt/coil) | loading pictures | Apache-2.0 |
| [OkHttp](https://github.com/square/okhttp) | network requests | Apache-2.0 |
| [Kotlin](https://kotlinlang.org) and [kotlinx.coroutines](https://github.com/Kotlin/kotlinx.coroutines) | the language and its libraries | Apache-2.0 |

### Fonts

| Font | Used for | Licence |
|---|---|---|
| [Noto Sans](https://fonts.google.com/noto) (Regular and Bold; copyright 2022 The Noto Project Authors) | text in the channel rows | SIL Open Font License 1.1, [licenses/NotoSans-OFL.txt](licenses/NotoSans-OFL.txt) |
| [DejaVu Sans](https://dejavu-fonts.github.io) (`symbols.ttf`: a copy cut down to 13 symbol characters, still named "DejaVu Sans") | symbols in the channel rows (bullet, star, check marks, arrows, squares) | Bitstream Vera licence for the original glyphs, DejaVu's own changes in the public domain. The copyright notice has to go with the font and is no longer inside the cut-down file, so it is shipped as [licenses/DejaVu-LICENSE.txt](licenses/DejaVu-LICENSE.txt) |

## Data services

- **TMDB.** Film and show details, pictures and ratings can come from [The Movie Database](https://www.themoviedb.org) when you add your own API key. *This product uses the TMDB API but is not endorsed or certified by TMDB.*
- **IMDb ratings (optional, off by default).** If you turn on IMDb ratings, the app downloads IMDb's free `title.ratings.tsv.gz` and `title.basics.tsv.gz` files from `datasets.imdbws.com` straight to your device. IMDb provides it for personal and non-commercial use; see [IMDb's data-use terms](https://developer.imdb.com/non-commercial-datasets/). Only each film's or show's IMDb number, rating, vote count, year, and names are kept (as a small index on your device); everything else in the files is discarded as it downloads. Information courtesy of IMDb (https://www.imdb.com). Used with permission for personal, non-commercial use. IMDb is not affiliated with this project.
- **Demo mode (`--demo`).** The demo is a made-up provider: its channels, programmes, films, shows and artwork are invented and drawn by this project's own script (`tools/make_demo.py`), using the Open Sans font listed above. Playing in the demo streams public test videos (for example from Mux, Bitmovin and Apple's developer examples) straight from their servers; nothing from them is included in this project.
- **Your provider.** Channels, films, shows, guides and pictures come from the playlist or account you add. They are not part of this project, and this project does not provide any.

## Trademarks

Names such as Android, Fire TV, Linux, Windows, Qt, mpv, FFmpeg, Open Sans, Noto and TMDB belong to their owners. They are used here only to say what the software works with, and no endorsement is claimed.
