# FastHazard for Android

The application of FastHazard on Android phones and tablets: the web build of the program (`wasm/app`) in a WebView,
packed in an APK. It is the same program as in the browser, with the compact touch layout on small screens.

## Get it

CI builds it with every web build (`.github/workflows/wasm.yml`, job *android apk*): the artifact
`fasthazard-android` holds the APK. Install it with `adb install -r app-debug.apk`, or copy it to the phone and open
it (allow installing from that app once). With the signing secrets set (see below), CI makes a signed release APK.

## Build and run it on this computer

With Android Studio installed (it brings the Android SDK and Java) and Emscripten for the page of the app (see
[wasm/README.md](../wasm/README.md); the scripts find it in `EMSDK`, `~/emsdk`, `C:\emsdk` or next to this repository):

```bash
android/run.sh            # Linux and macOS
android\run.bat           # Windows (or a double click)
```

builds the page of the app (`wasm/run.py --build-only app`: what changed), the APK, and runs it: on the phone that
is connected with USB debugging, or on the emulator of Android Studio, which it starts when none runs (the first
emulator of the Device Manager, or `-PfhAvd=<name>`). The log of the app follows (the start log of `MainActivity`
and the console of its page) until Ctrl+C. Other forms:

```bash
android/run.sh build                                  # only the APK: android/app/build/outputs/apk/debug/
FH_WEB_DIR=<folder app/ of a web build> android/run.sh # a page built elsewhere (the CI artifact wasm-web), as it is
```

The first run downloads Gradle 8.14.3 once and adds the Gradle wrapper (`gradlew`, `gradlew.bat`, `gradle/`): commit
it; Android Studio then opens the folder `android/` as a project, with the page in `../build-wasm/wasm/app` (or
`-PfhWebDir=<folder>` in the Gradle settings). The emulator: a **Google Play** system image (API 36), with Android
System WebView updated in the Play Store of the emulator (the app needs WebView 153 or newer, see below).

## How it works

- `MainActivity.kt` serves the files of the web build from the APK on `https://appassets.androidplatform.net`
  (WebViewAssetLoader): a secure origin, like the website, so the data services of FastHazard and open data work as
  in the browser. Links to other sites open in the browser of the phone; file inputs open the Android file picker.
- The program runs threads (WebAssembly with shared memory). That needs a cross-origin isolated page: the app sends
  the isolation headers with its own files and puts its origin on the cross-origin isolated allowlist of the WebView
  (androidx.webkit 1.18, `Profile#setCrossOriginIsolatedAllowlist`). This needs **Android System WebView 153 or
  newer** (September 2026); on an older WebView the start page asks to update it in the Play Store.
- `wasm/app/index.html` sees the app by its user agent (`FastHazardAndroid/<version>`): it then does not register
  the service worker the website uses for isolation.
- Android 10 (API 29) or newer.

## Release signing (CI)

Set the repository secrets `ANDROID_KEYSTORE_BASE64` (the keystore, `base64 -w0 fh.keystore`),
`ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_ALIAS` and `ANDROID_KEY_PASSWORD`. Make a keystore once with
`keytool -genkeypair -v -keystore fh.keystore -alias fasthazard -keyalg RSA -keysize 4096 -validity 10000`, and keep
it safe: updates of the app must be signed with the same key.
