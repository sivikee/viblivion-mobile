// The Android port's native side of its Java (toolchain/android/java), built apart from Win32Compat.h: the app's
// folders, the log and the touch controls' game controller. Plain C++ here, so the engine side can include it.
#pragma once
#ifdef __ANDROID__

#include <string>

namespace port
{
namespace android
{
    // The app's folder on shared storage (Android/data/<app>/files): Data, the ini, saves. Reachable over USB.
std::string GameFolder();
    // What the app brings with it, unpacked by SetupActivity.java: preset.txt, Glyphs.
std::string AppFolder();
    // Once, first thing in main: stderr goes to logcat and to viblivion.log in the game folder.
void Start();
    // Game thread, before each event pump: hands what the on-screen controls hold down (TouchControls.java) to a
    // virtual game controller, there only while they are on and no other controller is connected.
void UpdateTouchPad();
}  // namespace android
}  // namespace port

#endif
