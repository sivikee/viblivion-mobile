#!/bin/sh
# The Android app from a checkout: dependencies (once), libmain.so, the .apk.
#   toolchain/android/build.sh [out.apk]
# Needs the Android SDK with an NDK (r28 is what this was built with), build-tools and a platform (35 or newer), a JDK
# (17 or newer), CMake, Ninja, Python 3, make and curl. Install the result with: adb install -r build/android/Oblivion.apk
set -e
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
. "$HERE/ndk.sh"
cd "$ROOT"
python3 -I toolchain/tools/get_deps.py
[ -f build/android-deps/lib/libglslang-all.a ] || "$HERE/build-deps.sh"
cmake -G Ninja -B build/android -DCMAKE_TOOLCHAIN_FILE=toolchain/android/toolchain-android.cmake
ninja -C build/android
"$HERE/package.sh" build/android ${1:+"$1"}
