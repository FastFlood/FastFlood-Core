#!/usr/bin/env bash
# FastHazard for Android on this computer (README.md): builds the page of the app (wasm/run.py --build-only app, with
# Emscripten from where it is installed) and the APK, and runs it on the phone that is connected or on the emulator of
# Android Studio, with its log. Needs Android Studio (its SDK and its Java); the first run adds the Gradle wrapper.
#   android/run.sh [run | build] [Gradle options, such as -PfhAvd=<emulator>]
#   FH_WEB_DIR=<folder app/ of a web build> android/run.sh      (that web build, as it is)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(dirname "$here")"

# Java for Gradle 8 (as CI: Android plugin 8.13, Gradle 8.14), which runs on Java 17 to 24: the first of those of
# FH_JAVA_HOME, Android Studio and JAVA_HOME, else a JDK 21 or 17 installed. (Newer Android Studios bring Java 25, on
# which Gradle 8 stops at once.) The SDK: as set, else Android Studio's.
first_dir() { for d in "$@"; do if [ -n "$d" ] && [ -e "$d" ]; then dirname "$(dirname "$d")"; return; fi; done; }
java_version() { "$1/bin/java" -XshowSettings:properties -version 2>&1 | sed -n 's/.*java.specification.version = //p'; }
JAVA_FOUND=""
for j in "${FH_JAVA_HOME:-}" "/Applications/Android Studio.app/Contents/jbr/Contents/Home" "$HOME/android-studio/jbr" \
         "/opt/android-studio/jbr" "/snap/android-studio/current/jbr" "${JAVA_HOME:-}" \
         /Library/Java/JavaVirtualMachines/*-{21,17}*/Contents/Home /usr/lib/jvm/*-{21,17}-*; do
  [ -n "$j" ] && [ -x "$j/bin/java" ] || continue
  v="$(java_version "$j")"; v="${v%%.*}"
  if [ -n "$v" ] && [ "$v" -ge 17 ] && [ "$v" -le 24 ]; then JAVA_FOUND="$j"; echo "Java $v: $j"; break; fi
done
JAVA_HOME="$JAVA_FOUND"
ANDROID_HOME="$(first_dir "${ANDROID_HOME:+$ANDROID_HOME/platform-tools/adb}" "$HOME/Library/Android/sdk/platform-tools/adb" \
  "$HOME/Android/Sdk/platform-tools/adb")"
[ -n "$JAVA_HOME" ] || { echo "No Java 17 to 24 for Gradle 8: install Java 21 (Temurin), or set FH_JAVA_HOME" >&2; exit 1; }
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
