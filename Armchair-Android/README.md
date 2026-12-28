# ArmchairIPTV for Android (Android TV, Fire TV, phones and tablets)

A native Kotlin and Jetpack Compose app, package `app.armchair.tv`. It runs on Android 5.1 (API 22) and newer and shows the TV interface or the touch interface depending on the device (Settings can override it).
The full build steps are in the main README under Building. In short:

## Build

You need Android Studio (a recent release) or a JDK 17 or 21 with Gradle 8.7, and Android SDK Platform 35.

- **Android Studio:** open this folder, let Gradle sync (set Gradle JDK to 17 or 21 if it complains), choose the **release** build variant, then Build > Build Bundle(s) / APK(s) > Build APK(s), or press Run with a device connected. A real Fire TV or Android TV box over `adb`, an Android TV emulator or Waydroid all work.
- **Command line:** `gradle assembleRelease`, then `adb install -r app/build/outputs/apk/release/app-release.apk`. `gradle assembleDebug` makes a debug build instead, in `app/build/outputs/apk/debug/`.

A release build you make yourself is signed with Android's debug key, so it cannot be installed over an APK signed with a different key; uninstall that one first.
To sign with your own key, put a `keystore.properties` file next to `settings.gradle.kts` with `storeFile`, `storePassword`, `keyAlias` and `keyPassword`. Keep the key and that file out of the repository.

## Debug mode

The notes that only help to find a fault (screen rate asked for, address opened, icon changes) are off in normal use. Turn them on with
`adb shell am start -n app.armchair.tv/.MainActivity --ez debug true` (this start only) or by creating an empty file
`/sdcard/Android/data/app.armchair.tv/files/debug` (every start). Read them with `adb logcat -s armchair ArmchairIcon`. Warnings and errors always show.
