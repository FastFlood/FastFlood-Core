#!/usr/bin/env bash
# Builds the Android app (a debug APK) from the web build of FastHazard. Needs the Android SDK (ANDROID_HOME, or
# Android Studio), JDK 17 and Gradle 8.14 or newer; the web build first: wasm/build_wasm.sh (or the folder app/ of the
# artifact wasm-web of CI, given as the first argument).
#   android/build_apk.sh [folder app/ of the web build]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
web="${1:-$here/../build-wasm/wasm/app}"
if [ ! -f "$web/fasthazard_app.wasm" ]; then
  echo "No web build in $web: run wasm/build_wasm.sh first, or give the folder app/ of the web build" >&2
  exit 1
fi
gradle -p "$here" assembleDebug -PfhWebDir="$(cd "$web" && pwd)"
echo "APK: $here/app/build/outputs/apk/debug/app-debug.apk"
echo "Install on a phone with USB debugging: adb install -r $here/app/build/outputs/apk/debug/app-debug.apk"
