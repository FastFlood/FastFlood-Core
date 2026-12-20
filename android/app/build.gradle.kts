// The app: MainActivity shows the web build of FastHazard (the folder app/ of the web build) from the assets of the
// APK. The web build is not made here: give its folder with -PfhWebDir=<folder> (default: ../build-wasm/wasm/app,
// what android/run.bat and run.sh build first, as wasm/run.py --build-only app does).
import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

val fhWebDir: String = (project.findProperty("fhWebDir") as String?)
    ?: rootProject.file("../build-wasm/wasm/app").absolutePath
// a build on this computer (no version code given, as CI gives): installed as its own app, "FastHazard dev"
// (org.fasthazard.app.dev), next to the one from CI or the store, which it can not replace (another signing key, a
// lower version code)
val fhLocal = project.findProperty("fhVersionCode") == null
val fhAppId = "org.fasthazard.app" + if (fhLocal) ".dev" else ""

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
        debug {
            if (fhLocal) {
                applicationIdSuffix = ".dev"
                versionNameSuffix = "-dev"
                resValue("string", "app_name", "FastHazard dev")
            }
        }
    }
    buildFeatures {
        resValues = true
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
}

kotlin {
    compilerOptions {
        jvmTarget = JvmTarget.JVM_17
    }
}

dependencies {
    implementation("androidx.webkit:webkit:1.18.0")
    implementation("androidx.activity:activity-ktx:1.10.1")
    // the password manager of the device (MainActivity: Credential Manager; the Play services part for Android 13 and
    // older, where Google Password Manager answers)
    implementation("androidx.credentials:credentials:1.5.0")
    implementation("androidx.credentials:credentials-play-services-auth:1.5.0")
}

// the web build must be there: an APK without it would only show an empty page
tasks.named("preBuild") {
    doFirst {
        if (!file("$fhWebDir/index.html").exists() || !file("$fhWebDir/fasthazard_app.wasm").exists()) {
            throw GradleException("No web build in $fhWebDir: build it first (android/run.bat or run.sh do, or wasm/run.py --build-only app) or give -PfhWebDir=<folder app/ of the web build>")
        }
    }
}

// --- on this computer: android/run.bat and run.sh (README.md) ---------------------------------------------------------
// fhDevice: a phone that is connected (USB debugging) or an emulator that runs, else the emulator of Android Studio is
// started (-PfhAvd=<name>, else the first; Device Manager makes one) and the task waits until it has started.
// fhRun: the app on it (installDebug), started, and its log (the start log of the app: MainActivity, and the console
// of its page) until Ctrl+C.

fun sdkTool(path: String): String =
    android.sdkDirectory.resolve(path + if (System.getProperty("os.name").startsWith("Windows")) ".exe" else "").path

fun output(vararg command: String): String {
    val p = ProcessBuilder(*command).redirectErrorStream(true).start()
    return p.inputStream.bufferedReader().readText().also { p.waitFor() }
}

val fhDevice = tasks.register("fhDevice") {
    doLast {
        val adb = sdkTool("platform-tools/adb")
        val running = output(adb, "devices").lines().drop(1).filter { it.endsWith("\tdevice") }
        if (running.isNotEmpty()) {
            logger.lifecycle("On ${running.first().substringBefore('\t')}")
            return@doLast
        }
        val emulator = sdkTool("emulator/emulator")
        val avd = (project.findProperty("fhAvd") as String?)
            ?: output(emulator, "-list-avds").lines().map { it.trim() }.firstOrNull { it.isNotEmpty() && !it.contains('|') }
            ?: throw GradleException("No phone connected and no emulator: make one in Android Studio (Device Manager, a Google Play image of API 36), or connect a phone with USB debugging")
        val log = layout.buildDirectory.file("emulator.log").get().asFile.apply { parentFile.mkdirs() }
        logger.lifecycle("Starting the emulator $avd (its log: $log)")
        ProcessBuilder(emulator, "-avd", avd, "-gpu", "host").redirectErrorStream(true).redirectOutput(log).start()
        output(adb, "wait-for-device")
        val until = System.currentTimeMillis() + 5 * 60_000
        while (output(adb, "shell", "getprop", "sys.boot_completed").trim() != "1") {
            if (System.currentTimeMillis() > until) throw GradleException("The emulator has not started in 5 minutes: $log")
            Thread.sleep(2000)
        }
    }
}

tasks.matching { it.name == "installDebug" }.configureEach { mustRunAfter(fhDevice) }

tasks.register("fhRun") {
    dependsOn(fhDevice, "installDebug")
    doLast {
        val adb = sdkTool("platform-tools/adb")
        output(adb, "logcat", "-c")
        output(adb, "shell", "am", "start", "-n", "$fhAppId/org.fasthazard.app.MainActivity")
        logger.lifecycle("FastHazard runs; its log follows (Ctrl+C ends the log, not the app)")
        // (through the log of Gradle: a task runs in the Gradle daemon, whose own output does not reach the console)
        val log = ProcessBuilder(adb, "logcat", "-v", "time", "-s", "FastHazard:I", "chromium:I")
            .redirectErrorStream(true).start()
        log.inputStream.bufferedReader().useLines { lines -> lines.forEach { logger.lifecycle(it) } }
    }
}
