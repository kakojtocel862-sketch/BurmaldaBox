plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "app.memeparty.controller"
    compileSdk = 35

    defaultConfig {
        applicationId = "app.memeparty.controller"
        minSdk = 26
        targetSdk = 34          // 34, чтобы не включать принудительный edge-to-edge Android 15
        versionCode = 1
        versionName = "1.0"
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
// Внешних библиотек нет: приложение — оболочка вокруг системного WebView.
