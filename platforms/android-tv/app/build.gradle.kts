plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("com.chaquo.python")
}

android {
    namespace = "app.memeparty.controller"
    compileSdk = 35

    defaultConfig {
        applicationId = "app.memeparty.tv"
        minSdk = 26
        targetSdk = 34          // 34, чтобы не включать принудительный edge-to-edge Android 15
        versionCode = 1
        versionName = "1.0"
        ndk { abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64") }   // процессоры ТВ-приставок и эмулятора
    }
    buildTypes {
        release {
            isMinifyEnabled = false
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
}
// Сервер игры (Python) запускается прямо на устройстве через Chaquopy; пакеты pip не нужны.
chaquopy {
    defaultConfig { version = "3.11" }
}
