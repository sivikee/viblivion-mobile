// AndroidPort.h. The JNI functions belong to io.github.viblivion.TouchControls and run on Android's UI thread; they
// only leave values here, which the game's thread picks up.
#ifdef __ANDROID__

#include "Port/Android/AndroidPort.h"
#include "Port/Mobile/SaveSync.h"
#include <SDL.h>
#include <SDL_system.h>
#include <android/log.h>
#include <atomic>
#include <fcntl.h>
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

namespace port
{
bool InputMenuMode();   // Port/Platform.h (not includable here): a menu, loading screen or movie is up
}

namespace
{
std::atomic<bool> g_bWanted;      // the controls are on and no other controller is connected
std::atomic<bool> g_bPadReady;    // the virtual pad is open
std::atomic<bool> g_abDown[SDL_CONTROLLER_BUTTON_MAX];
std::atomic<bool> g_abTapped[SDL_CONTROLLER_BUTTON_MAX];   // pressed since the last pump, even if let go since
std::atomic<int> g_aiAxis[SDL_CONTROLLER_AXIS_MAX];
std::atomic<bool> g_abAxisTapped[SDL_CONTROLLER_AXIS_MAX];   // a trigger's
SDL_Joystick* g_pPad;   // game thread only

bool IsTrigger(int i) { return i == SDL_CONTROLLER_AXIS_TRIGGERLEFT || i == SDL_CONTROLLER_AXIS_TRIGGERRIGHT; }

void DetachPad()
{
    SDL_JoystickClose(g_pPad);
    g_pPad = nullptr;
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
    {
        if (SDL_JoystickIsVirtual(i))
        {
            SDL_JoystickDetachVirtual(i);
            break;
        }
    }
}

void AttachPad()
{
    SDL_VirtualJoystickDesc kDesc;
    SDL_zero(kDesc);
    kDesc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    kDesc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    kDesc.naxes = SDL_CONTROLLER_AXIS_MAX;
    kDesc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    kDesc.name = "Touch controls";
    int iIndex = SDL_JoystickAttachVirtualEx(&kDesc);
    if (iIndex >= 0)
        g_pPad = SDL_JoystickOpen(iIndex);
}

    // stderr's lines, to logcat and viblivion.log. Plain read and write: a FILE waiting in a read stays locked, and
    // fflush(0) at the game's exit would wait for it for good.
void* LogThread(void* apFd)
{
    const int iIn = (int)(intptr_t)apFd;
    const int iLog =
        open((port::android::GameFolder() + "/viblivion.log").c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    char acLine[1024];
    size_t uiLen = 0;
    for (ssize_t n; (n = read(iIn, acLine + uiLen, sizeof(acLine) - 1 - uiLen)) > 0;)
    {
        if (iLog >= 0)
            (void)!write(iLog, acLine + uiLen, (size_t)n);
        uiLen += (size_t)n;
        acLine[uiLen] = 0;
        char* pStart = acLine;
        while (char* pEnd = strchr(pStart, '\n'))
        {
            *pEnd = 0;
            __android_log_write(ANDROID_LOG_INFO, "viblivion", pStart);
            pStart = pEnd + 1;
        }
        if (pStart == acLine && uiLen == sizeof(acLine) - 1)   // a line longer than the buffer, in pieces
        {
            __android_log_write(ANDROID_LOG_INFO, "viblivion", pStart);
            pStart += uiLen;
        }
        uiLen = strlen(pStart);
        memmove(acLine, pStart, uiLen);
    }
    return nullptr;
}
}  // namespace

namespace port
{
namespace android
{
std::string GameFolder()
{
    const char* p = SDL_AndroidGetExternalStoragePath();
    return p ? p : "";
}

std::string AppFolder()
{
    const char* p = SDL_AndroidGetInternalStoragePath();
    return std::string(p ? p : "") + "/app";
}

void Start()
{
    int aiPipe[2];
    pthread_t kThread;
    if (!pipe(aiPipe) && !pthread_create(&kThread, nullptr, LogThread, (void*)(intptr_t)aiPipe[0]))
    {
        pthread_detach(kThread);
        dup2(aiPipe[1], STDERR_FILENO);
        close(aiPipe[1]);
        setvbuf(stderr, nullptr, _IOLBF, 0);
    }
    setenv("TMPDIR", AppFolder().c_str(), 0);   // there is no /tmp
}

void UpdateTouchPad()
{
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER))
        return;
    const bool bWanted = g_bWanted;
    if (bWanted != (g_pPad != nullptr))
    {
        if (bWanted)
            AttachPad();
        else
            DetachPad();
        g_bPadReady = g_pPad != nullptr;
        fprintf(stderr, "Touch controls: %s\n", g_pPad ? "on" : "off");
    }
    if (!g_pPad)
        return;
    for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; ++i)
    {
        const bool bTapped = g_abTapped[i].exchange(false);
        SDL_JoystickSetVirtualButton(g_pPad, i, bTapped || g_abDown[i] ? 1 : 0);
    }
    for (int i = 0; i < SDL_CONTROLLER_AXIS_MAX; ++i)
    {
        int iValue = g_aiAxis[i];
        if (IsTrigger(i))   // raw axes span both signs: triggers rest at the bottom
            iValue = g_abAxisTapped[i].exchange(false) || iValue ? 32767 : -32768;
        SDL_JoystickSetVirtualAxis(g_pPad, i, (Sint16)iValue);
    }
}
}  // namespace android
}  // namespace port

extern "C"
{
JNIEXPORT void JNICALL Java_io_github_viblivion_TouchControls_nativeButton(JNIEnv*, jclass, jint aiButton,
                                                                           jboolean abDown)
{
    if (aiButton < 0 || aiButton >= SDL_CONTROLLER_BUTTON_MAX)
        return;
    if (abDown)
        g_abTapped[aiButton] = true;
    g_abDown[aiButton] = abDown;
}

    // Sticks: -32767 to 32767. Triggers: 0 or 32767.
JNIEXPORT void JNICALL Java_io_github_viblivion_TouchControls_nativeAxis(JNIEnv*, jclass, jint aiAxis, jint aiValue)
{
    if (aiAxis < 0 || aiAxis >= SDL_CONTROLLER_AXIS_MAX)
        return;
    if (IsTrigger(aiAxis) && aiValue)
        g_abAxisTapped[aiAxis] = true;
    g_aiAxis[aiAxis] = aiValue;
}

JNIEXPORT void JNICALL Java_io_github_viblivion_TouchControls_nativeWantPad(JNIEnv*, jclass, jboolean abWanted)
{
    g_bWanted = abWanted;
}

JNIEXPORT jboolean JNICALL Java_io_github_viblivion_TouchControls_nativePadReady(JNIEnv*, jclass)
{
    return g_bPadReady;
}

JNIEXPORT jboolean JNICALL Java_io_github_viblivion_TouchControls_nativeMenuMode(JNIEnv*, jclass)
{
    return port::InputMenuMode();
}

// The Sync saves button's text as UTF-8; null while there is no such button.
JNIEXPORT jbyteArray JNICALL Java_io_github_viblivion_TouchControls_nativeSyncLabel(JNIEnv* apEnv, jclass)
{
    if (!port::SaveSyncOffered())
        return nullptr;
    const std::string k = port::SaveSyncLabel();
    jbyteArray pOut = apEnv->NewByteArray((jsize)k.size());
    if (pOut)
        apEnv->SetByteArrayRegion(pOut, 0, (jsize)k.size(), (const jbyte*)k.data());
    return pOut;
}

JNIEXPORT void JNICALL Java_io_github_viblivion_TouchControls_nativeSync(JNIEnv* apEnv, jclass, jbyteArray apDevice)
{
    std::string k((size_t)apEnv->GetArrayLength(apDevice), '\0');
    apEnv->GetByteArrayRegion(apDevice, 0, (jsize)k.size(), (jbyte*)&k[0]);
    port::SaveSyncPress(k);
}
}

#endif
