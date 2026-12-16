#!/usr/bin/env bash
# FastHazard for Android on this computer (README.md): builds the page of the app (wasm/run.py --build-only app, with
# Emscripten from where it is installed) and the APK, and runs it on the phone that is connected or on the emulator of
# Android Studio, with its log. Needs Android Studio (its SDK and its Java); the first run adds the Gradle wrapper.
#   android/run.sh [run | build] [Gradle options, such as -PfhAvd=<emulator>]
#   FH_WEB_DIR=<folder app/ of a web build> android/run.sh      (that web build, as it is)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(dirname "$here")"

# Java and the SDK: as set, else those of Android Studio
first_dir() { for d in "$@"; do if [ -n "$d" ] && [ -e "$d" ]; then dirname "$(dirname "$d")"; return; fi; done; }
JAVA_HOME="$(first_dir "${JAVA_HOME:+$JAVA_HOME/bin/java}" "/Applications/Android Studio.app/Contents/jbr/Contents/Home/bin/java" \
  "$HOME/android-studio/jbr/bin/java" "/opt/android-studio/jbr/bin/java" "/snap/android-studio/current/jbr/bin/java")"
ANDROID_HOME="$(first_dir "${ANDROID_HOME:+$ANDROID_HOME/platform-tools/adb}" "$HOME/Library/Android/sdk/platform-tools/adb" \
  "$HOME/Android/Sdk/platform-tools/adb")"
[ -n "$JAVA_HOME" ] || { echo "No Java: install Android Studio, or set JAVA_HOME" >&2; exit 1; }
[ -n "$ANDROID_HOME" ] || { echo "No Android SDK: start Android Studio once (it installs it), or set ANDROID_HOME" >&2; exit 1; }
export JAVA_HOME ANDROID_HOME

task=fhRun
case "${1:-}" in
  build) task=assembleDebug; shift ;;
  run) shift ;;
esac

# the page of the app
web="${FH_WEB_DIR:-}"
if [ -z "$web" ]; then
  source "$root/tools/wasm/activate_emsdk.sh"
  python3 "$root/wasm/run.py" app --build-only
  web="$root/build-wasm/wasm/app"
fi

# the Gradle wrapper, the first time: made with Gradle 8.14.3 (as CI), downloaded once
if [ ! -x "$here/gradlew" ]; then
  gradle_home="${XDG_CACHE_HOME:-$HOME/.cache}/fasthazard/gradle-8.14.3"
  if [ ! -x "$gradle_home/bin/gradle" ]; then
    echo "Gradle 8.14.3, once, to make the wrapper: $gradle_home"
    mkdir -p "$(dirname "$gradle_home")"
    zip="$(mktemp)"
    curl -fL -o "$zip" https://services.gradle.org/distributions/gradle-8.14.3-bin.zip
    unzip -q -o "$zip" -d "$(dirname "$gradle_home")"
    rm -f "$zip"
  fi
  "$gradle_home/bin/gradle" -p "$here" wrapper --gradle-version 8.14.3
fi

exec "$here/gradlew" -p "$here" "$task" -PfhWebDir="$(cd "$web" && pwd)" "$@"
