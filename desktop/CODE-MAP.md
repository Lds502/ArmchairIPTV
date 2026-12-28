# Where things are

## The three layers

| Folder | What it is | Needs Qt? |
|---|---|---|
| `core/` | Everything that does not draw or play: playlists, the guide, search, settings rows, saved lists, network clients. One job per file, tested against the Python app. | No |
| `qt/` | The glue to Qt and mpv: the `Backend` object the screens talk to, the player, the video item, models. | Yes |
| `qml/` | The screens. | Yes |
| `app/` | `main.cpp` (start-up) and the Windows resource file. | Yes |
| `demo/`, `tools/make_demo.py` | The demo provider's pictures, and the script that draws them and writes `core/demo_data.h` (channels, guide pools, films, shows). `core/demo_client.h` serves them to the app (`--demo`). | No |

## `qt/backend.h` and `qt/backend/`

`Backend` is one class that the screens call. `backend.h` keeps what Qt's meta-object compiler (moc) has to see: the `Q_PROPERTY` lines, the `Q_INVOKABLE` methods (the ones QML can call), the `signals:` and the constructor.

The rest is in files under `qt/backend/`. Each is **included inside the class body** (`#include "backend/xxx.inc"`), so it holds members, not a class of its own. They have no `Q_INVOKABLE`, properties or signals, which is why they can live outside `backend.h` without moc having to read them.

| File | What is in it |
|---|---|
| `properties.inc` | The values the screens read: settings-backed ones and the TV screens' own state |
| `accessors.inc` | Small accessors (the player, `close`, forgetting cached settings) |
| `playback.inc` | What is playing: pause, seek, stalls, ending, the 20 s memory check |
| `guide.inc` | How old the guide may get, refreshing it, checking extra links |
| `live_extras.inc` | Catch-up, rewinding, recording |
| `search_and_favourites.inc` | Search and favourites internals |
| `films_and_shows.inc` | Films and shows internals |
| `library.inc` | Where you left off, recommendations, TMDB, IMDb ratings (`core/imdb.h`), the settings files |
| `desktop.inc` | Refresh-rate matching, keep-awake, autostart, the window icon, trailers |
| `diagnostics.inc` | Debug mode only: the window-thread watcher and the graphics-card note |
| `settings.inc` | Settings internals |
| `playlists.inc` | Favourites and playlists internals |
| `categories.inc` | Category rows |
| `loading.inc` | Loading a playlist: channels, films, shows, the guide fetchers |

To add a method that QML calls, put it in `backend.h` with `Q_INVOKABLE`. To add one that only C++ uses, put it in the `.inc` for its job.

## `qml/`

These are compiled into the program. To try a change without building, start it with `ARMCHAIR_QML=<this folder>`.

| File | What it is |
|---|---|
| `Main.qml` | The window: the key handling, the rail, the guide, the film grids, search, episodes |
| `PlayerControls.qml` | The on-screen controls over full-screen video (progress bar, transport buttons) |
| `TrackMenu.qml` | The audio / subtitle / favourites / info menu over video |
| `Splash.qml` | The first-launch splash |
| `DetailsFull.qml` | A film's whole description on one screen |
| `Glyph.qml` | Media icons drawn in code |
| `SettingsScreen.qml`, `SetupForm.qml`, `PlaylistsScreen.qml`, `FavouritesScreen.qml`, `LibraryScreen.qml` | The other full screens |
| `MovieInfo.qml`, `VodMenu.qml`, `ResumeMenu.qml`, `ChannelMenu.qml`, `ImportOverlay.qml` | Menus and overlays |
| `Preview.qml`, `VideoSurface.qml`, `Backdrop.qml`, `Logo.qml`, `RoundImage.qml`, `MarqueeText.qml`, `FadeIn.qml`, `Busy.qml`, `InfoRows.qml`, `LayoutShot.qml` | Small building blocks |
| `Lazy.qml` | Builds a full screen the first time it is opened |
| `round.frag`, `round.frag.qsb` | The shader `RoundImage.qml` draws with, and its compiled form (the command is in the file) |

The files cut out of `Main.qml` (`PlayerControls`, `TrackMenu`, `Splash`, `DetailsFull`) are given the window's root item as `app` when `Main.qml` makes them (`app: root`), and use `app.fs`, `app.th` and so on where `Main.qml` used `root.fs`. They keep the same `id` in `Main.qml` (`hud`, `trackMenu`, ...), so the rest of the window talks to them as before.

## Debug mode

Off by default (that includes the key-hint strip at the bottom of the TV screen). Turn on with `--debug`, `ARMCHAIR_DEBUG=1`, or an empty file named `debug` in the app folder. See `BUILD-WINDOWS.md` and `BUILD-APP.md`.

## Style

`.clang-format` holds the style (4 spaces, 130 columns). To format after editing:

    clang-format -i qt/*.h app/main.cpp
    clang-format -i --assume-filename=x.h qt/backend/*.inc

The generated tables (`core/*table*.h`, `core/prefs_data.h`) are left as they are: formatting would spoil their columns.

## Fonts
`fonts/` holds the subtitle font (Open Sans Regular and Bold, SIL Open Font License, see `fonts/OFL.txt`). The Windows build and the AppImage copy the folder next to the program, and `qt/player.h` hands it to mpv as `sub-fonts-dir`. Subtitle font setting: Settings > Subtitles.
