# Armchair TV (Android TV / Fire TV)
Open this folder in Android Studio (Ladybug or newer), let Gradle sync, pick your Android TV VM or Waydroid
device and press Run. Or: `gradle wrapper && ./gradlew assembleDebug && adb install -r app/build/outputs/apk/debug/app-debug.apk`
Milestone 1: login (Xtream or M3U), group + channel list, live playback, Up/Down zap, Back to list.

## Debug mode

The notes that only help to find a fault (screen rate asked for, address opened, icon changes) are off in normal use. Turn them on with
`adb shell am start -n app.armchair.tv/.MainActivity --ez debug true` (this start only) or by creating an empty file
`/sdcard/Android/data/app.armchair.tv/files/debug` (every start). Read them with `adb logcat -s armchair ArmchairIcon`. Warnings and errors always show.

