#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Offline Qt 6.7.3 APK packaging using the Android SDK directly.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
build=$(realpath -m "${1:-$root/build/mobile-android}")
: "${ANDROID_SDK_ROOT:?}" "${ANDROID_NDK_ROOT:?}" "${JAVA_HOME:?}" "${QT_HOST_PATH:?}" "${QT_ANDROID:?}"
export PATH="$JAVA_HOME/bin:$ANDROID_SDK_ROOT/build-tools/35.0.0:$PATH"
platform="$ANDROID_SDK_ROOT/platforms/android-35/android.jar"
qtjava="$QT_ANDROID/src/android/java"
stage="$build/android-build"
sourceDir="$root/src/mobile/android"
"$QT_ANDROID/bin/qt-cmake" -S "$root/src/mobile" -B "$build" -GNinja \
    -DCMAKE_BUILD_TYPE=Release -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
    -DQT_HOST_PATH="$QT_HOST_PATH"
cmake --build "$build" --parallel 2 --target rldraw_mobile_prepare_apk_dir
"$QT_HOST_PATH/bin/androiddeployqt" --input "$build/android-rldraw_mobile-deployment-settings.json" \
    --output "$stage" --android-platform android-35 --aux-mode --release
work=$(mktemp -d "$build/pack.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
cd "$work"
mkdir -p classes dex lib/arm64-v8a
sed 's/-- %%INSERT_APP_LIB_NAME%% --/rldraw_mobile/g' "$sourceDir/AndroidManifest.xml" > AndroidManifest.xml
aapt2 compile --dir "$sourceDir/res" -o app.zip
aapt2 compile --dir "$qtjava/res" -o qt.zip
aapt2 compile "$stage/res/values/libs.xml" -o .
aapt2 link -I "$platform" --manifest AndroidManifest.xml -A "$stage/assets" \
    --min-sdk-version 26 --target-sdk-version 34 -o unsigned.apk app.zip qt.zip values_libs.arsc.flat
javac -source 11 -target 11 -cp "$platform:$stage/libs/*" -d classes \
    "$qtjava"/src/org/qtproject/qt/android/bindings/*.java "$sourceDir"/src/org/rldraw/mobile/*.java
jar cf bindings.jar -C classes .
d8 --min-api 26 --lib "$platform" --output dex bindings.jar "$stage"/libs/*.jar
cp dex/classes*.dex .
cp "$stage"/libs/arm64-v8a/*.so lib/arm64-v8a/
"$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" --strip-unneeded lib/arm64-v8a/*.so
zip -q unsigned.apk classes*.dex lib/arm64-v8a/*.so
zipalign -f 4 unsigned.apk aligned.apk
key="${RL_DEBUG_KEY:-$HOME/.android/rl-draw-debug.keystore}"
if [ ! -f "$key" ]; then
    mkdir -p "$(dirname "$key")"
    keytool -genkeypair -keystore "$key" -storepass android -keypass android -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=RL Draw,C=TR"
fi
out="$build/RL-Draw-arm64-debug.apk"
apksigner sign --ks "$key" --ks-key-alias androiddebugkey --ks-pass pass:android --out "$out" aligned.apk
apksigner verify --verbose "$out"
aapt dump badging "$out" | grep -E "^(package:|launchable-activity:|native-code:|sdkVersion:)"
echo "$out"
