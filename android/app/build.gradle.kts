plugins {
    alias(libs.plugins.android.application)
}

android {
    namespace = "pl.gnss.app"
    compileSdk = 36

    defaultConfig {
        applicationId = "pl.gnss.app"
        minSdk = 24
        targetSdk = 36
        versionCode = 1
        versionName = "1.0"
    }
    buildTypes {
        release { isMinifyEnabled = false }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

dependencies {
    implementation(project(":core"))
}
