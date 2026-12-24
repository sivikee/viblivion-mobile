# Android (arm64): the NDK's own toolchain file with this port's settings (ANDROID_NDK_HOME, as ndk.sh finds it).
#   toolchain/android/build.sh        dependencies, libmain.so and the .apk in one go
# Android 10 is the minimum: from API 29 __thread is real thread-local storage, not the emulated calls.
if(NOT DEFINED ENV{ANDROID_NDK_HOME})
    message(FATAL_ERROR "Set ANDROID_NDK_HOME, or build with toolchain/android/build.sh")
endif()
set(ANDROID_ABI arm64-v8a)
set(ANDROID_PLATFORM android-29)
set(ANDROID_STL c++_static)
include($ENV{ANDROID_NDK_HOME}/build/cmake/android.toolchain.cmake)
