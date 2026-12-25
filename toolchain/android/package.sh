#!/bin/sh
# Packs libmain.so, SDL2 and its Java, the app's Java and its assets as a signed .apk, with the SDK's own tools (no
# Gradle).
#   toolchain/android/package.sh [build/android] [out.apk]
# ANDROID_VERSION (default 0.1.0) names the version. Needs a JDK (17 or newer).
# Signing: ANDROID_KEYSTORE, ANDROID_KEYSTORE_PASSWORD and ANDROID_KEY_ALIAS; without them, a key of this machine's made
# once. Android updates an app only with one signed by the same key, so releases must keep theirs.
set -e
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
. "$HERE/ndk.sh"
BUILD="${1:-$ROOT/build/android}"
OUT="${2:-$BUILD/Oblivion.apk}"
DEPS="${ANDROID_DEPS:-$ROOT/build/android-deps}"
VERSION="${ANDROID_VERSION:-0.1.0}"
TARGET=36   # Play Protect refuses to install apps made for much older versions than the device's
[ -f "$BUILD/libmain.so" ] || { echo "package.sh: no $BUILD/libmain.so" >&2; exit 1; }
[ -n "${JAVA_HOME:-}" ] && PATH="$JAVA_HOME/bin:$PATH"
java -version >/dev/null 2>&1 || { echo "package.sh: no Java: set JAVA_HOME to a JDK, 17 or newer" >&2; exit 1; }
TOOLS=$ANDROID_HOME/build-tools/$(newest "$ANDROID_HOME/build-tools")
PLATFORM=$(ls -d "$ANDROID_HOME"/platforms/android-* | grep -E 'android-[0-9]+$' | sort -t- -k2 -V | tail -1)/android.jar
STRIP=$(echo "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin/llvm-strip)
# 1.2.3 -> 10203
CODE=$(echo "$VERSION" | sed 's/[^0-9.].*//' | awk -F. '{ print $1 * 10000 + $2 * 100 + $3 }')
[ "$CODE" -gt 0 ] || CODE=1

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT INT TERM
mkdir -p "$W/assets/app" "$W/assets/licenses" "$W/classes" "$W/apk/lib/arm64-v8a"
cp "$HERE/preset.txt" "$W/assets/app/"
cp -R "$ROOT/toolchain/glyphs" "$W/assets/app/Glyphs"
cp "$DEPS"/licenses/* "$W/assets/licenses/"
"$TOOLS/aapt2" compile --dir "$HERE/res" -o "$W/res.zip"
"$TOOLS/aapt2" link -o "$W/base.apk" -I "$PLATFORM" --manifest "$HERE/AndroidManifest.xml" -A "$W/assets" \
    --min-sdk-version $ANDROID_MIN --target-sdk-version $TARGET --version-code "$CODE" --version-name "$VERSION" \
    "$W/res.zip"
find "$HERE/java" "$DEPS/java" -name '*.java' >"$W/sources"
javac -nowarn -Xlint:-options -source 11 -target 11 -encoding UTF-8 -classpath "$PLATFORM" -d "$W/classes" @"$W/sources" 2>"$W/javac.log" ||
    { cat "$W/javac.log" >&2; exit 1; }
jar cf "$W/classes.jar" -C "$W/classes" .
"$TOOLS/d8" --release --min-api $ANDROID_MIN --lib "$PLATFORM" --output "$W/apk" "$W/classes.jar"
"$STRIP" --strip-unneeded -o "$W/apk/lib/arm64-v8a/libmain.so" "$BUILD/libmain.so"
"$STRIP" --strip-unneeded -o "$W/apk/lib/arm64-v8a/libSDL2.so" "$DEPS/lib/libSDL2.so"
# Libraries are stored, not compressed: Android maps them straight from the .apk, at 16 KB page boundaries.
(cd "$W/apk" && zip -qX "$W/base.apk" classes.dex && zip -qX0 "$W/base.apk" lib/arm64-v8a/*.so)
"$TOOLS/zipalign" -f -P 16 4 "$W/base.apk" "$W/aligned.apk"

if [ -z "${ANDROID_KEYSTORE:-}" ]; then
    ANDROID_KEYSTORE=$HOME/.cache/viblivion-android/local.keystore
    ANDROID_KEYSTORE_PASSWORD=viblivion
    ANDROID_KEY_ALIAS=viblivion
    if [ ! -f "$ANDROID_KEYSTORE" ]; then
        mkdir -p "$(dirname "$ANDROID_KEYSTORE")"
        keytool -genkeypair -keystore "$ANDROID_KEYSTORE" -storepass "$ANDROID_KEYSTORE_PASSWORD" -alias "$ANDROID_KEY_ALIAS" \
            -keyalg RSA -keysize 3072 -validity 10000 -dname "CN=viblivion local build" 2>/dev/null
    fi
fi
export ANDROID_KEYSTORE_PASSWORD
rm -f "$OUT"
"$TOOLS/apksigner" sign --ks "$ANDROID_KEYSTORE" --ks-key-alias "$ANDROID_KEY_ALIAS" --ks-pass env:ANDROID_KEYSTORE_PASSWORD \
    --v4-signing-enabled false --out "$OUT" "$W/aligned.apk"
echo "$OUT"
