// The app: MainActivity shows the web build of FastHazard (the folder app/ of the web build) from the assets of the
// APK. The web build is not made here: give its folder with -PfhWebDir=<folder> (default: ../build-wasm/wasm/app,
// what wasm/build_wasm.sh makes).
plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

val fhWebDir: String = (project.findProperty("fhWebDir") as String?)
    ?: rootProject.file("../build-wasm/wasm/app").absolutePath

android {
    namespace = "org.fasthazard.app"
    compileSdk = 36

    defaultConfig {
        applicationId = "org.fasthazard.app"
        minSdk = 29
        targetSdk = 36
        versionCode = (project.findProperty("fhVersionCode") as String?)?.toInt() ?: 1
        versionName = (project.findProperty("fhVersionName") as String?) ?: "1.0"
    }

    // a release build is signed when the key is given (CI: the secrets of android.yml); otherwise only debug builds
    val ks = System.getenv("FH_ANDROID_KEYSTORE")
    if (ks != null && file(ks).exists()) {
        signingConfigs {
            create("release") {
                storeFile = file(ks)
                storePassword = System.getenv("FH_ANDROID_KEYSTORE_PASSWORD")
                keyAlias = System.getenv("FH_ANDROID_KEY_ALIAS")
                keyPassword = System.getenv("FH_ANDROID_KEY_PASSWORD")
            }
        }
        buildTypes.getByName("release").signingConfig = signingConfigs.getByName("release")
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
    }

    sourceSets.getByName("main").assets.srcDir(fhWebDir)

    androidResources {
        // the program and its data are read as they are (faster start, and they are compressed already)
        noCompress += listOf("wasm", "data", "tif", "gpkg")
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
}

dependencies {
    implementation("androidx.webkit:webkit:1.18.0")
    implementation("androidx.activity:activity-ktx:1.10.1")
}

// the web build must be there: an APK without it would only show an empty page
tasks.named("preBuild") {
    doFirst {
        if (!file("$fhWebDir/index.html").exists() || !file("$fhWebDir/fasthazard_app.wasm").exists()) {
            throw GradleException("No web build in $fhWebDir: build it first (wasm/build_wasm.sh) or give -PfhWebDir=<folder app/ of the web build>")
        }
    }
}
