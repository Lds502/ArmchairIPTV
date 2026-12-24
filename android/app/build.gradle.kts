import java.util.Properties

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}
// Release signing: keystore.properties (next to settings.gradle.kts, kept out of git) names the key. Without it the release build is
// signed with the debug key, so it still installs for testing but is not one to publish.
val keystoreProps = Properties().apply {
    val f = rootProject.file("keystore.properties")
    if (f.exists()) f.inputStream().use { load(it) }
}
android {
    namespace = "app.armchair.tv"
    compileSdk = 35
    defaultConfig {
        applicationId = "app.armchair.tv"
        minSdk = 22          // Fire OS 5 / older Fire Sticks
        targetSdk = 34
        versionCode = 10
        versionName = "0.9.0"
    }
    signingConfigs {
        if (keystoreProps.isNotEmpty()) {
            create("release") {
                storeFile = rootProject.file(keystoreProps.getProperty("storeFile"))
                storePassword = keystoreProps.getProperty("storePassword")
                keyAlias = keystoreProps.getProperty("keyAlias")
                keyPassword = keystoreProps.getProperty("keyPassword") ?: keystoreProps.getProperty("storePassword")
            }
        }
    }
    buildTypes {
        release {
            // smaller and quicker to start on a Fire Stick: unused library code and resources are dropped
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            signingConfig = signingConfigs.getByName(if (keystoreProps.isNotEmpty()) "release" else "debug")
        }
    }
    compileOptions { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
    kotlinOptions { jvmTarget = "17" }
    buildFeatures { compose = true }
}
dependencies {
    implementation(platform("androidx.compose:compose-bom:2024.06.00"))
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.foundation:foundation")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.0")
    implementation("androidx.lifecycle:lifecycle-viewmodel-compose:2.8.3")
    implementation("androidx.media3:media3-exoplayer:1.7.1")
    implementation("androidx.media3:media3-exoplayer-hls:1.7.1")
    implementation("androidx.media3:media3-ui:1.7.1")
    // Software audio decoding (E-AC-3, AC-3, DTS, TrueHD...) for boxes whose hardware has no decoder for them (NextLib, FFmpeg for media3; its first number is the media3 version it goes with).
    implementation("io.github.anilbeesetti:nextlib-media3ext:1.7.1-0.9.0")
    implementation("io.coil-kt:coil-compose:2.6.0")
    implementation("androidx.recyclerview:recyclerview:1.3.2")   // the channel rows as Android views (RowList.kt)
    implementation("androidx.profileinstaller:profileinstaller:1.3.1")   // installs baseline-prof.txt on devices without the Play Store (a Fire Stick)
    implementation("com.squareup.okhttp3:okhttp:4.12.0")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.8.1")
    testImplementation("junit:junit:4.13.2")
}
