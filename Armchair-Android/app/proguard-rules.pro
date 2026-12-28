# Optional TLS providers OkHttp looks for; not present on Android.
-dontwarn org.conscrypt.**
-dontwarn org.bouncycastle.**
-dontwarn org.openjsse.**
-dontwarn okhttp3.internal.platform.**
# Fonts are looked up by name at run time (res/font/notosans_*).
-keepclassmembers class **.R$font { public static <fields>; }
-keep class app.armchair.tv.** { *; }
# The FFmpeg audio decoder is created by name (reflection) and calls back from native code.
-keep class androidx.media3.decoder.ffmpeg.** { *; }
-keep class androidx.media3.exoplayer.audio.** { *; }
-keep class org.jellyfin.** { *; }
-keep class **.*Ffmpeg* { *; }
-keep class **.ffmpeg.** { *; }
-keep class io.github.anilbeesetti.** { *; }
