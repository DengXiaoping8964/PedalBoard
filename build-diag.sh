#!/usr/bin/env bash
# Manual build of the minimal JUCE diagnostic APK (PedalBoard-diag.apk).
# Same pipeline/flags/keystore as build-apk.sh; see that file for why
# Gradle is not used in this sandbox.
set -euo pipefail

PORT_ROOT="$(cd "$(dirname "$0")" && pwd)"
PROJECT_ROOT="$(cd "$PORT_ROOT/.." && pwd)"
JUCE_DIR="${JUCE_DIR:-$PROJECT_ROOT/JUCE}"
BUILD="$PROJECT_ROOT/build-manual-diag"
OUT_APK="$PROJECT_ROOT/PedalBoard-diag.apk"
ABIS=("arm64-v8a" "x86_64")

: "${JAVA_HOME:?Set JAVA_HOME (JDK 17), e.g. source ../android-env.sh}"
: "${ANDROID_HOME:?Set ANDROID_HOME, e.g. source ../android-env.sh}"
NDK="${ANDROID_NDK_HOME:-$ANDROID_HOME/ndk/28.1.13356709}"
BT="$ANDROID_HOME/build-tools/35.0.0"
ANDROID_JAR="$ANDROID_HOME/platforms/android-35/android.jar"
export TMPDIR="${TMPDIR:-$PROJECT_ROOT/.tmp}"
mkdir -p "$TMPDIR" "$BUILD"

echo "== Native libraries (diag) =="
for abi in "${ABIS[@]}"; do
    dir="$PROJECT_ROOT/build-native-diag/$abi"
    mkdir -p "$dir"
    cmake -S "$PORT_ROOT/diag/android/app" -B "$dir" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="$abi" \
        -DANDROID_PLATFORM=android-24 \
        -DANDROID_STL=c++_static \
        -DANDROID_CPP_FEATURES="exceptions rtti" \
        -DANDROID_ARM_NEON=TRUE \
        -DANDROID_WEAK_API_DEFS=ON \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_FLAGS="-O2 -fsigned-char" \
        -DCMAKE_C_FLAGS="-O2 -fsigned-char" \
        -DJUCE_DIR="$JUCE_DIR" > /dev/null
    cmake --build "$dir" -j2
    mkdir -p "$BUILD/lib/$abi"
    cp "$dir/libjuce_jni.so" "$BUILD/lib/$abi/libjuce_jni.so"
    "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" \
        --strip-unneeded "$BUILD/lib/$abi/libjuce_jni.so"
done

echo "== Resources + manifest (aapt2) =="
rm -rf "$BUILD/gen" "$BUILD/classes" "$BUILD/dex"
mkdir -p "$BUILD/gen" "$BUILD/classes" "$BUILD/dex"
"$BT/aapt2" compile --dir "$PORT_ROOT/diag/android/app/src/main/res" \
    -o "$BUILD/compiled-res.zip"
sed 's/<manifest /<manifest package="com.sen.pedalboard.diag" /' \
    "$PORT_ROOT/diag/android/app/src/main/AndroidManifest.xml" > "$BUILD/AndroidManifest.xml"
"$BT/aapt2" link -o "$BUILD/unsigned.apk" \
    -I "$ANDROID_JAR" \
    --manifest "$BUILD/AndroidManifest.xml" \
    --java "$BUILD/gen" \
    --min-sdk-version 24 \
    --target-sdk-version 31 \
    --version-code 2 \
    --version-name 1.0 \
    "$BUILD/compiled-res.zip"

echo "== Java (JUCE JuceActivity + PedalBoardApp) =="
find "$JUCE_DIR/modules/juce_core/native/javacore" \
     "$JUCE_DIR/modules/juce_gui_basics/native/javaopt" \
     "$PORT_ROOT/android/app/src/main/java" \
     "$BUILD/gen" -name '*.java' > "$BUILD/sources.txt"
"$JAVA_HOME/bin/javac" -source 17 -target 17 \
    -classpath "$ANDROID_JAR" \
    -d "$BUILD/classes" @"$BUILD/sources.txt"
"$JAVA_HOME/bin/jar" cf "$BUILD/classes.jar" -C "$BUILD/classes" .
"$BT/d8" --lib "$ANDROID_JAR" --min-api 24 \
    --output "$BUILD/dex" "$BUILD/classes.jar"

echo "== Package =="
cp "$BUILD/unsigned.apk" "$BUILD/packaged.apk"
(cd "$BUILD/dex" && zip -q "$BUILD/packaged.apk" classes.dex)
(cd "$BUILD" && zip -q -0 "$BUILD/packaged.apk" \
    lib/arm64-v8a/libjuce_jni.so lib/x86_64/libjuce_jni.so)
"$BT/zipalign" -p -f 4 "$BUILD/packaged.apk" "$BUILD/aligned.apk"

# Reuse the main app's debug keystore so both APKs share a signer.
KEYSTORE="$PROJECT_ROOT/build-manual/debug.keystore"
if [ ! -f "$KEYSTORE" ]; then
    mkdir -p "$(dirname "$KEYSTORE")"
    "$JAVA_HOME/bin/keytool" -genkeypair \
        -keystore "$KEYSTORE" \
        -storepass android -keypass android \
        -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=Android Debug,O=Android,C=US"
fi

"$BT/apksigner" sign \
    --ks "$KEYSTORE" \
    --ks-pass pass:android --key-pass pass:android \
    --out "$OUT_APK" "$BUILD/aligned.apk"

echo "== Verify =="
"$BT/apksigner" verify --verbose "$OUT_APK" | sed -n "1,5p"
"$BT/aapt2" dump badging "$OUT_APK" | sed -n "1,8p"
ls -lh "$OUT_APK"
echo "APK: $OUT_APK"
