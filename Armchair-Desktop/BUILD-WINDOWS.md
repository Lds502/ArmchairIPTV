# Building ArmchairIPTV for Windows

**Status: first Windows build, not compiled or run yet.** The program is written against Qt 6 and libmpv, and the Windows differences
(see below) were added without a Windows compiler, so expect a few compile errors on the first run: paste them back and they get fixed.

## What you need
- Windows 10 or 11, 64-bit.
- [MSYS2](https://www.msys2.org) (the installer; default folder `C:\msys64`).
- Optional: [Inno Setup 6](https://jrsoftware.org/isinfo.php), if you also want a `setup.exe` rather than just a folder and a zip.

## Build
1. Start **MSYS2 UCRT64** from the Start menu (the one with the UCRT64 name, not "MSYS" or "MINGW64").
2. Update once: `pacman -Syu` (it may ask you to close the window and start it again; do, then run `pacman -Syu` again).
3. Go to the source folder (a drive appears as `/c/`, `/d/`), for example `cd /c/Users/you/Downloads/armchair/desktop`.
4. `bash tools/build_windows.sh`

The first run installs the compiler, Qt and libmpv (10 to 20 minutes). The result:

- `dist/ArmchairIPTV/armchairiptv.exe`: double-click to run; the whole folder is the program (copy it anywhere).
- `dist/ArmchairIPTV-windows-x64.zip`: the same folder zipped.
- `dist/ArmchairIPTV-<version>-setup.exe`: only when Inno Setup is installed.

`CLEAN=1 bash tools/build_windows.sh` rebuilds from nothing.

## Where things are on Windows
- Settings: the registry, `HKEY_CURRENT_USER\Software\dopeiptv` (the same place dopeIPTV on Windows keeps them).
- Log: `%LOCALAPPDATA%\ArmchairIPTV\armchair.log` (a line `---- start ----` begins each run).
- Debug mode (for finding out why playback stuttered): the checks that cost a little all the time are off by default. Turn them on by starting with `armchairiptv.exe --debug`, or by setting `ARMCHAIR_DEBUG=1`, or by putting an empty file named `debug` in `%LOCALAPPDATA%\ArmchairIPTV\` (then a shortcut works too). It adds the `UI hitch`, `screen:`, `gpu:`, `drawing:`, `playback:`, `memory:` and `slow mpv call` lines to the log. Debug mode also shows the key-hint strip at the bottom of the TV screen and logs every 300th picture drawn.
- Everything else the app writes (guide, lists, pictures, shader cache, sounds, YouTube cookies file) is in the same folder, `%LOCALAPPDATA%\ArmchairIPTV\`. Files from older builds (`%LOCALAPPDATA%\armchair\`, `armchair.log`) are moved there on the first start.
- Recordings: `Videos\Recordings` in your user folder, unless you choose another folder in Settings.

## What works differently or not yet
- Hardware decoding: Hardware = mpv's `auto-safe`, which here is Direct3D 11 with a copy (the MSYS2 mpv's NVDEC does not work with the OpenGL drawing: tried, it fell to software), Hardware (copy) = `d3d11va-copy`, Software = `no`.
  The log says which one is in use ("hwdec-current").
- Menu sounds, matching the screen's refresh rate to the video, and the graphics-card monitor line in the log are Linux-only for now.
- Kept awake while open (no screen saver, no sleep), start with Windows (Settings > System), drives in the recording-folder browser and VPN detection (for the Nerd kill-switch options)
  have Windows versions.
- File names are UTF-8 (the program's manifest asks Windows for it), so a user folder with accents works. Needs Windows 10 version 1903 or newer.
- The guide's small corner preview needs Qt Multimedia and is left out (as in the AppImage).
- An unsigned program makes Windows SmartScreen say "unknown publisher": More info > Run anyway.
