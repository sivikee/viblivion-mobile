#!/bin/sh
# Static OpenAL Soft, glslang and the Bink-only FFmpeg for the Android build, and SDL2 as the shared library its Java
# side loads (that Java side goes to <dest>/java). arm64 only. Licence texts in <dest>/licenses.
#   toolchain/android/build-deps.sh [dest]     (default dest: build/android-deps)
# Needs the Android NDK (ndk.sh), CMake, Ninja, make, curl. Versions as the iOS build's (toolchain/ios/build-deps.sh).
set -e

SDL_VER=2.30.12
SDL_SHA=ac356ea55e8b9dd0b2d1fa27da40ef7e238267ccf9324704850d5d47375b48ea
OAL_VER=1.24.3
OAL_SHA=7e1fecdeb45e7f78722b776c5cf30bd33934b961d7fd2a11e0494e064cc631ce
GLSLANG_VER=16.6.0
GLSLANG_SHA=9c09b901149c729df745057dafa815278aaa101b84d2b6e14f16a42de52f97f2
FFMPEG_VER=7.1.5
FFMPEG_SHA=de668509caf9e35e3cd162473441fdb29538c6d96ed080292b3cf9e6fc5d558f

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
. "$HERE/ndk.sh"
DEST="${1:-$ROOT/build/android-deps}"
CACHE="${ANDROID_DEPS_CACHE:-$HOME/.cache/viblivion-android}"
NDK_BIN=$(echo "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin)
JOBS=$(getconf _NPROCESSORS_ONLN)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT INT TERM
mkdir -p "$CACHE"

sha() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
# fetch <url> <sha256> <cache name>: the file in the cache, checked.
fetch() {
    f="$CACHE/$3"
    if [ ! -f "$f" ] || [ "$(sha "$f")" != "$2" ]; then
        curl -sSfL -o "$f.part" "$1"
        [ "$(sha "$f.part")" = "$2" ] || { echo "build-deps.sh: $3 checksum mismatch" >&2; rm -f "$f.part"; exit 1; }
        mv "$f.part" "$f"
    fi
    echo "$f"
}
build() {
    src=$1 name=$2
    shift 2
    cmake -G Ninja -S "$src" -B "$W/build-$name" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$W/install" \
        -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a \
        -DANDROID_PLATFORM=android-$ANDROID_MIN -DANDROID_STL=c++_static -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        "-DCMAKE_C_FLAGS=-ffile-prefix-map=$W=." "-DCMAKE_CXX_FLAGS=-ffile-prefix-map=$W=." \
        "$@" >"$W/$name.log" 2>&1 || { tail -30 "$W/$name.log"; exit 1; }
    cmake --build "$W/build-$name" >>"$W/$name.log" 2>&1 || { grep -m20 'error:' "$W/$name.log" | cut -c1-300; exit 1; }
    cmake --install "$W/build-$name" >/dev/null
}

echo "SDL2 $SDL_VER"
tar -xzf "$(fetch "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL2-$SDL_VER.tar.gz" $SDL_SHA SDL2-$SDL_VER.tar.gz)" -C "$W"
build "$W/SDL2-$SDL_VER" sdl2 -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST=OFF

echo "OpenAL Soft $OAL_VER"
tar -xzf "$(fetch "https://github.com/kcat/openal-soft/archive/refs/tags/$OAL_VER.tar.gz" $OAL_SHA openal-soft-$OAL_VER.tar.gz)" -C "$W"
build "$W/openal-soft-$OAL_VER" openal -DLIBTYPE=STATIC -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_TESTS=OFF \
    -DALSOFT_INSTALL_CONFIG=OFF -DALSOFT_INSTALL_HRTF_DATA=OFF -DALSOFT_INSTALL_AMBDEC_PRESETS=OFF \
    -DALSOFT_INSTALL_UTILS=OFF -DALSOFT_EMBED_HRTF_DATA=OFF -DALSOFT_RTKIT=OFF -DALSOFT_BACKEND_SDL2=OFF \
    -DALSOFT_REQUIRE_OPENSL=ON

echo "glslang $GLSLANG_VER"
tar -xzf "$(fetch "https://github.com/KhronosGroup/glslang/archive/refs/tags/$GLSLANG_VER.tar.gz" $GLSLANG_SHA glslang-$GLSLANG_VER.tar.gz)" -C "$W"
build "$W/glslang-$GLSLANG_VER" glslang -DBUILD_SHARED_LIBS=OFF -DENABLE_OPT=OFF -DENABLE_HLSL=OFF \
    -DENABLE_GLSLANG_BINARIES=OFF -DENABLE_SPVREMAPPER=OFF -DGLSLANG_TESTS=OFF -DGLSLANG_ENABLE_INSTALL=ON \
    -DENABLE_PCH=OFF

echo "FFmpeg $FFMPEG_VER (Bink only)"
tar -xJf "$(fetch "https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VER.tar.xz" $FFMPEG_SHA ffmpeg-$FFMPEG_VER.tar.xz)" -C "$W"
mkdir "$W/build-ffmpeg"
CC=$NDK_BIN/aarch64-linux-android$ANDROID_MIN-clang
( cd "$W/build-ffmpeg" && "$W/ffmpeg-$FFMPEG_VER/configure" --prefix=/ \
    --disable-everything --disable-programs --disable-doc --disable-network --disable-autodetect \
    --disable-avdevice --disable-avfilter --disable-postproc --disable-swresample --disable-debug \
    --enable-static --disable-shared --enable-pic \
    --enable-decoder=bink,binkaudio_rdft,binkaudio_dct --enable-demuxer=bink --enable-protocol=file --enable-swscale \
    --enable-cross-compile --target-os=android --arch=aarch64 --enable-pthreads \
    --cc="$CC" --cxx="$CC++" --ar="$NDK_BIN/llvm-ar" --ranlib="$NDK_BIN/llvm-ranlib" --nm="$NDK_BIN/llvm-nm" \
    --strip="$NDK_BIN/llvm-strip" >"$W/ffmpeg.log" 2>&1 &&
  make -j"$JOBS" >>"$W/ffmpeg.log" 2>&1 && make install DESTDIR="$W/install" >>"$W/ffmpeg.log" 2>&1 ) ||
    { tail -30 "$W/ffmpeg.log"; exit 1; }

rm -rf "$DEST"
mkdir -p "$DEST/lib" "$DEST/licenses"
cp -R "$W/install/include" "$DEST/include"
cp "$W/install/lib/libSDL2.so" "$W/install/lib/libopenal.a" "$W/install/lib/libavformat.a" \
    "$W/install/lib/libavcodec.a" "$W/install/lib/libavutil.a" "$W/install/lib/libswscale.a" "$DEST/lib/"
cp -R "$W/SDL2-$SDL_VER/android-project/app/src/main/java" "$DEST/java"
# From target SDK 34 on, a receiver has to say whether other apps may send to it, or registering it throws. Bluetooth's
# broadcasts come from another app; the USB ones from the system and this app.
HID=$DEST/java/org/libsdl/app/HIDDeviceManager.java
sed -e 's/registerReceiver(mUsbBroadcast, filter)/registerReceiver(mUsbBroadcast, filter, Build.VERSION.SDK_INT >= 33 ? Context.RECEIVER_NOT_EXPORTED : 0)/' \
    -e 's/registerReceiver(mBluetoothBroadcast, filter)/registerReceiver(mBluetoothBroadcast, filter, Build.VERSION.SDK_INT >= 33 ? Context.RECEIVER_EXPORTED : 0)/' \
    "$HID" >"$W/hid.java"
[ "$(grep -c 'registerReceiver(.*EXPORTED : 0)' "$W/hid.java")" = 2 ] || { echo "build-deps.sh: SDL's receivers changed" >&2; exit 1; }
mv "$W/hid.java" "$HID"
# One archive of glslang's.
{
    echo "CREATE $DEST/lib/libglslang-all.a"
    for a in "$W"/install/lib/libglslang*.a "$W"/install/lib/libSPIRV*.a "$W"/install/lib/libGenericCodeGen.a \
        "$W"/install/lib/libMachineIndependent.a "$W"/install/lib/libOSDependent.a; do
        [ -f "$a" ] && echo "ADDLIB $a"
    done
    echo SAVE
    echo END
} >"$W/glslang.mri"
"$NDK_BIN/llvm-ar" -M <"$W/glslang.mri"
cp "$W/SDL2-$SDL_VER/LICENSE.txt" "$DEST/licenses/SDL2-LICENSE.txt"
cp "$W/openal-soft-$OAL_VER/COPYING" "$DEST/licenses/openal-soft-COPYING.txt"
cp "$W/glslang-$GLSLANG_VER/LICENSE.txt" "$DEST/licenses/glslang-LICENSE.txt"
cp "$W/ffmpeg-$FFMPEG_VER/COPYING.LGPLv2.1" "$DEST/licenses/FFmpeg-LGPL-2.1.txt"
ls -l "$DEST/lib"
