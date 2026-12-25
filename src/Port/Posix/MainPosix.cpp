// POSIX entry point: indexes Data and runs WinMain with the command line joined as Windows passes it.
#ifndef _WIN32

#include "AsyncFile.h"
#include "Port/Win32Compat.h"
#include "Port/Platform.h"
#include "RHI/RHI.h"
#include "Port/Switch/SwitchPort.h"
#include <string>
#include <dirent.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if TARGET_OS_IOS
#include <SDL.h>
#include <SDL_main.h>   // main becomes SDL_main: SDL2main starts UIKit, then runs it
#include "Port/iOS/IosPort.h"
#elif defined(__ANDROID__)
#include <SDL.h>
#include <SDL_main.h>   // main becomes SDL_main, which SDL's activity calls on its own thread
#include "Port/Android/AndroidPort.h"
#endif
void ExitTrace(const char* apText);   // Main.cpp

int WinMain(HINSTANCE hInInstance, HINSTANCE hPrevInstance, LPSTR pCmdLine, int nCmdShow);

#if TARGET_OS_IOS || defined(__ANDROID__)
// The first run's Oblivion.ini: Oblivion_default.ini with the app's preset.txt over it ("Section:Key=value" lines,
// '#' comments), for a phone's GPU and memory. Later runs keep the player's settings.
static void PrepareMobileIni(const std::string& akAppFolder)
{
    const char kIni[] = "My Games\\Oblivion\\Oblivion.ini";
    struct stat kStat;
    if (!stat("My Games/Oblivion/Oblivion.ini", &kStat))
        return;
    mkdir("My Games", 0777);
    mkdir("My Games/Oblivion", 0777);
    if (FILE* pIn = fopen("Oblivion_default.ini", "rb"))
    {
        if (FILE* pOut = fopen("My Games/Oblivion/Oblivion.ini", "wb"))
        {
            char ac[65536];
            for (size_t n; (n = fread(ac, 1, sizeof(ac), pIn)) > 0;)
                fwrite(ac, 1, n, pOut);
            fclose(pOut);
        }
        fclose(pIn);
    }
    FILE* f = fopen((akAppFolder + "/preset.txt").c_str(), "r");
    if (!f)
        return;
    char acLine[512];
    while (fgets(acLine, sizeof(acLine), f))
    {
        acLine[strcspn(acLine, "\r\n")] = 0;
        char* pColon = strchr(acLine, ':');
        char* pEq = pColon ? strchr(pColon, '=') : 0;
        if (acLine[0] == '#' || !pEq)
            continue;
        *pColon = *pEq = 0;
        WritePrivateProfileStringA(acLine, pColon + 1, pEq + 1, kIni);
    }
    fclose(f);
    port::FlushIniWrites();   // the file exists now, so no later start would write the preset
}

// Without a Plugins.txt the game loads Oblivion.esm alone. An installer writes one on a computer; here the first start
// does, with the DLCs that are in Data. Mods stay off until they're turned on in Data Files.
static void PreparePlugins()
{
    static const char* const kNames[] = {"Oblivion.esm",
                                         "DLCShiveringIsles.esp",
                                         "DLCBattlehornCastle.esp",
                                         "DLCFrostcrag.esp",
                                         "DLCHorseArmor.esp",
                                         "DLCMehrunesRazor.esp",
                                         "DLCOrrery.esp",
                                         "DLCSpellTomes.esp",
                                         "DLCThievesDen.esp",
                                         "DLCVileLair.esp",
                                         "Knights.esp"};
    const char kList[] = "Local/Oblivion/Plugins.txt";
    struct stat kStat;
    if (!stat(kList, &kStat))
        return;
    std::string kFound[sizeof(kNames) / sizeof(kNames[0])];
    DIR* pData = opendir("Data");
    if (!pData)
        return;
    while (dirent* pEntry = readdir(pData))
        for (size_t i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++)
            if (!strcasecmp(pEntry->d_name, kNames[i]))
                kFound[i] = pEntry->d_name;
    closedir(pData);
    mkdir("Local", 0777);
    mkdir("Local/Oblivion", 0777);
    if (FILE* f = fopen(kList, "w"))
    {
        for (const std::string& k : kFound)
            if (!k.empty())
                fprintf(f, "%s\n", k.c_str());
        fclose(f);
    }
}
#endif

#if TARGET_OS_IOS
static void CopyIfMissing(const std::string& akFrom, const char* apTo)
{
    struct stat kStat;
    if (!stat(apTo, &kStat))
        return;
    FILE* pIn = fopen(akFrom.c_str(), "rb");
    if (!pIn)
        return;
    if (FILE* pOut = fopen(apTo, "wb"))
    {
        char ac[65536];
        for (size_t n; (n = fread(ac, 1, sizeof(ac), pIn)) > 0;)
            fwrite(ac, 1, n, pOut);
        fclose(pOut);
    }
    fclose(pIn);
}

// A game built into the app (ViblivionEverywhere's Make an iOS .ipa puts it in Oblivion.app/Game, for any
// sideloading tool): Documents/Data becomes a link to its Data, which stays read-only in the app, unless the player
// has a Data folder of their own there. The ini and Plugins.txt are copied out once, as the player's to change. The
// app's folder moves with each update, so the link is made again each start.
static void UseBundledGame()
{
    std::string kGame = port::ios::BundleFolder() + "/Game";
    struct stat kStat;
    if (stat((kGame + "/Data/Oblivion.esm").c_str(), &kStat))
        return;
    if (lstat("Data", &kStat) || S_ISLNK(kStat.st_mode) || (S_ISDIR(kStat.st_mode) && rmdir("Data") == 0))
    {
        unlink("Data");
        symlink((kGame + "/Data").c_str(), "Data");
    }
    CopyIfMissing(kGame + "/Oblivion_default.ini", "Oblivion_default.ini");
    mkdir("Local", 0777);
    mkdir("Local/Oblivion", 0777);
    CopyIfMissing(kGame + "/Plugins.txt", "Local/Oblivion/Plugins.txt");
}
#endif

int main(int argc, char** argv)
{
#if TARGET_OS_IOS
    // The app's Documents folder is the game folder, as the Switch's SD card folder is: Data, Oblivion_default.ini,
    // and the ini, saves and Plugins.txt where a GOG install keeps them (My Games/Oblivion, Local/Oblivion).
    std::string kDocs = port::ios::DocumentsFolder();
    setenv("VIBLIVION_USER_DIR", kDocs.c_str(), 0);
    chdir(kDocs.c_str());
    UseBundledGame();
    // An empty folder until something is in it doesn't show in the Files app: Data there gives the game a place.
    mkdir("Data", 0777);
    struct stat kData;
    if (stat("Data/Oblivion.esm", &kData))
    {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Oblivion",
            "The game files aren't here yet. Install from your Mac or PC with ViblivionEverywhere (Install to iPhone), "
            "or copy your Oblivion folder's contents (Data, Oblivion_default.ini) into Oblivion's folder in the Files "
            "app or in Finder.", 0);
        return 1;
    }
    PrepareMobileIni(port::ios::BundleFolder());
    PreparePlugins();
#elif defined(__ANDROID__)
    // The app's folder on shared storage is the game folder, laid out as on iOS. SetupActivity.java has put the game's
    // files there, or found them, before it starts this.
    port::android::Start();
    std::string kGame = port::android::GameFolder();
    setenv("VIBLIVION_USER_DIR", kGame.c_str(), 0);
    if (kGame.empty() || chdir(kGame.c_str()))
    {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Oblivion", "The app's storage folder can't be opened.", 0);
        return 1;
    }
    PrepareMobileIni(port::android::AppFolder());
    PreparePlugins();
#elif !defined(__SWITCH__)
    // Started from Finder or a file manager the working folder is home: use the executable's if it holds Data.
    struct stat kStat;
    char acExe[4096];
    if (stat("Data", &kStat) && GetModuleFileNameA(0, acExe, sizeof(acExe)))
    {
        if (char* p = strrchr(acExe, '/'))
        {
            *p = 0;
            if (!stat((std::string(acExe) + "/Data").c_str(), &kStat))
                chdir(acExe);
        }
    }
#endif
    std::string kCmd;
    for (int i = 1; i < argc; ++i)
    {
        if (i > 1)
            kCmd += ' ';
        kCmd += argv[i];
    }
#ifdef __SWITCH__
    bool bFreshIni = false;   // VIBLIVION_SWITCH_FRESH_INI=1: benchmark on the settings a first start creates
    for (int i = 1; i < argc; ++i)
        bFreshIni |= !strcmp(argv[i], "VIBLIVION_SWITCH_FRESH_INI=1");
    port::nx::PrepareIni(bFreshIni);   // userAppInit (Horizon.cpp) already moved to the SD card home
    // nxlink arguments for testing without the SD card: NAME=value sets the environment, Section:Key=value the ini.
    // +Section:Key=value applies for this run only; %20 in a value is a space, %22 a quote.
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "VIBLIVION_SWITCH_PRESET_RUN=1"))
            port::nx::SessionPreset();
    for (int i = 1; i < argc; ++i)
    {
        std::string kArg = argv[i];
        bool bSession = !kArg.empty() && kArg[0] == '+';
        if (bSession)
            kArg.erase(0, 1);
        for (size_t p; (p = kArg.find("%20")) != std::string::npos;)
            kArg.replace(p, 3, " ");
        for (size_t p; (p = kArg.find("%22")) != std::string::npos;)
            kArg.replace(p, 3, "\"");
        size_t uiEq = kArg.find('=');
        if (uiEq == std::string::npos || !uiEq)
            continue;
        size_t uiColon = kArg.find(':');
        if (uiColon != std::string::npos && uiColon < uiEq && bSession)
            port::SetSessionIni(kArg.substr(0, uiColon).c_str(), kArg.substr(uiColon + 1, uiEq - uiColon - 1).c_str(),
                kArg.substr(uiEq + 1).c_str());
        else if (uiColon != std::string::npos && uiColon < uiEq)
            WritePrivateProfileStringA(kArg.substr(0, uiColon).c_str(), kArg.substr(uiColon + 1, uiEq - uiColon - 1).c_str(),
                kArg.substr(uiEq + 1).c_str(), "Oblivion.ini");
        else
            setenv(kArg.substr(0, uiEq).c_str(), kArg.substr(uiEq + 1).c_str(), 1);
        fprintf(stderr, "Switch: override %s%s\n", kArg.c_str(), bSession ? " (this run)" : "");
    }
    port::nx::ApplyDockProfile();
    port::nx::ProfilerStart();
    port::nx::GpuClockOverride();
#endif
    port::IndexDataFolder();
    int iResult = WinMain(0, 0, &kCmd[0], 1);
#ifdef __SWITCH__
    ExitTrace("WinMain returned");
#endif
    AsyncShutdown();
    port::ShutdownThreads();
    rhi::ShutdownForExit();
#ifdef __SWITCH__
    ExitTrace("threads and renderer down");
#endif
#ifdef __ANDROID__
    port::FlushIniWrites();  // GameActivity ends the process without exit()
#endif
    port::ShutdownPlatform();
#ifdef __SWITCH__
    ExitTrace("platform down");
#endif
    return iResult;
}

#endif
