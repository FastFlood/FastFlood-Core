# FastHazard for Android

The application of FastHazard on Android phones and tablets: the web build of the program (`wasm/app`) in a WebView,
packed in an APK. It is the same program as in the browser, with the compact touch layout on small screens.

## Get it

CI builds it with every web build (`.github/workflows/wasm.yml`, job *android apk*): the artifact
`fasthazard-android` holds the APK. Install it with `adb install -r app-debug.apk`, or copy it to the phone and open
it (allow installing from that app once). With the signing secrets set (see below), CI makes a signed release APK.

## Build it yourself

You need the Android SDK (Android Studio, or the command line tools with `ANDROID_HOME` set), JDK 17 and Gradle 8.14
or newer, and the web build:

```bash
wasm/build_wasm.sh            # the web build, in build-wasm/wasm
android/build_apk.sh          # the APK, in android/app/build/outputs/apk/debug/
```

`android/build_apk.sh <folder>` takes the folder `app/` of another web build (for example the CI artifact
`wasm-web`). Android Studio opens the folder `android/` as a project; give the web build with
`-PfhWebDir=<folder>` in the Gradle settings, or put it in `../build-wasm/wasm/app`.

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
