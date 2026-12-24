# Sourced by this folder's scripts: the Android SDK and NDK. ANDROID_HOME (or ANDROID_SDK_ROOT) and ANDROID_NDK_HOME
# win; else the SDK where Android Studio puts it, with its newest NDK.
: "${ANDROID_HOME:=${ANDROID_SDK_ROOT:-}}"
if [ -z "$ANDROID_HOME" ]; then
    for d in "$HOME/Library/Android/sdk" "$HOME/Android/Sdk"; do
        [ -d "$d" ] && ANDROID_HOME=$d && break
    done
fi
[ -d "$ANDROID_HOME" ] || { echo "no Android SDK: set ANDROID_HOME" >&2; exit 1; }
newest() { ls "$1" 2>/dev/null | sort -t. -k1,1n -k2,2n -k3,3n | tail -1; }
if [ -z "${ANDROID_NDK_HOME:-}" ]; then
    ANDROID_NDK_HOME=$ANDROID_HOME/ndk/$(newest "$ANDROID_HOME/ndk")
fi
[ -f "$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" ] || { echo "no Android NDK: set ANDROID_NDK_HOME" >&2; exit 1; }
export ANDROID_HOME ANDROID_NDK_HOME
ANDROID_MIN=29   # Android 10: ELF thread-local storage
