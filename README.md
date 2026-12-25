# viblivion-mobile

[![Download for iPhone and iPad](https://img.shields.io/github/v/release/sivikee/viblivion-mobile?filter=ios-v*&style=for-the-badge&label=iPhone%20and%20iPad&color=6E6E73&logo=apple&logoColor=white)](https://github.com/sivikee/viblivion-mobile/releases/latest)
[![Download for Android](https://img.shields.io/github/v/release/sivikee/viblivion-mobile?filter=android-v*&style=for-the-badge&label=Android&color=3DDC84&logo=android&logoColor=white)](https://github.com/sivikee/viblivion-mobile/releases?q=android)

A fork of [viblivion](https://github.com/new-coke/viblivion) by [new-coke](https://github.com/new-coke), the native
64-bit port of The Elder Scrolls IV: Oblivion (1.2.0416), with continued support for iPhone, iPad and Android. It
follows viblivion's releases, so every fix there comes here too.

viblivion is built on [tes4decomp-public](https://github.com/SurDno/tes4decomp-public) by
[SurDno](https://github.com/SurDno). All decompilation credit goes to that project.

Needs the original 2006 Oblivion (Game of the Year Deluxe, Steam or GOG), not Oblivion Remastered. No game data
included.

## iPhone and iPad

- **Install:** [ViblivionEverywhere](https://github.com/sivikee/ViblivionEverywhere), the launcher, does it for you. On
  a Mac, **Install to iPhone/iPad** signs the latest build with your Apple ID, installs it over USB and copies your game
  into it. On Windows or Linux, **Make an iPhone/iPad .ipa** puts your game inside the app for a sideloading tool
  (Sideloadly, AltStore and others). Running either again updates the app and keeps your saves.
- **The .ipa** on [Releases](https://github.com/sivikee/viblivion-mobile/releases) is unsigned, without game files.
  Needs iOS 16.3 or newer.
- **Controls:** touch controls in play while no controller is connected, taps in the menus, and any MFi, Xbox,
  PlayStation or Switch controller.

## Android

- **Install with ViblivionEverywhere:** [the launcher](https://github.com/sivikee/ViblivionEverywhere)'s **Install to
  Android** installs the latest build over USB and copies your game into it. Running it again updates the app and keeps
  your saves.
- **Or by hand:** get the .apk from [Releases](https://github.com/sivikee/viblivion-mobile/releases) (the newest
  "viblivion for Android"); it holds no game files. Copy your Oblivion folder to the device, install and start the app, and
  choose that folder: the app makes its own copy, so you can delete yours afterwards.
- **Needs** a 64-bit (arm64) device with Android 10 or newer and a recent graphics driver: Vulkan 1.2 with dynamic
  rendering, synchronization2, extended dynamic state 1 and 2 and push descriptors. Without them the app says so at start.
  GPUs that can't read the game's DXT textures (most Mali, the S26's Xclipse) get them decoded, which takes 4 to 8 times
  the memory.
- **Mods:** hold the app's icon and choose **Add game files** to add a folder with a `Data` folder in it.
- **Saves**, Oblivion.ini and Plugins.txt are in the app's folder, `Android/data/io.github.viblivion/files`, under
  `My Games/Oblivion` and `Local/Oblivion`. A computer connected over USB can open it.
  Uninstalling asks whether to keep the app's data.
- **Controls:** the iOS version's touch controls, and any controller Android knows. Back is the menus' Back, and opens the
  pause menu in play.
- **Problems:** `viblivion.log` and `RHI.log` in the app's folder say what happened.
- **Building:** `toolchain/android/build.sh`, with the Android SDK and NDK, a JDK (17 or newer), CMake, Ninja and Python 3.

## Sync saves

In Android v0.1.0 and newer; on iPhone and iPad, in releases after v0.1.5.

With [ViblivionEverywhere](https://github.com/sivikee/ViblivionEverywhere) open on your Windows, macOS or Linux computer
and both on the same Wi-Fi, tap **Sync saves** in the main or pause menu. The first time, allow the device on the computer
(both show the same code). The newest copy of each save wins, nothing is deleted, and replaced saves are kept in
`SaveSyncBackup`. iOS asks once whether Oblivion may use the local network: allow it. If the computer isn't found, put a
line `server 192.168.1.10` (its address) in `SaveSync.txt` in the game's folder.

## This fork

- **Branches:** `mobile` is the default branch: the mobile port, its releases, and where pull requests go. `main`
  follows viblivion's own `main`.
- **Issues** with the mobile port go [here](https://github.com/sivikee/viblivion-mobile/issues). For problems that
  happen on desktop too, report them to [viblivion](https://github.com/new-coke/viblivion/issues).

The rest of this page is viblivion's own README.

## Highlights

- Native on Windows, Linux and Mac on Vulkan, and a deko3d backend on Switch.
- 64-bit: big mod lists no longer run out of memory.
- Fewer open-world stutters.
- No frame cap, stable physics at any frame rate.
- Video settings apply live, with resolution scale, adaptive resolution and UI scale.
- HDR and anti-aliasing together.
- Controller support in every menu, with an on-screen keyboard and Xbox, PlayStation, Switch or Steam Deck button prompts.
- OBSE script mods work without OBSE. OBSE plugins (.dll) won't load because they patch the original 32-bit exe.
  I'll look to port over the most popular plugins' features.
- 45 to 60 fps handheld on Switch.

## Building

Build steps for every platform, plus debugging and lint, are in the wiki's
[Building the project](https://github.com/new-coke/viblivion/wiki/Building-the-project). Code conventions are in the
[Developer Style Guide](https://github.com/new-coke/viblivion/wiki/Developer-Style-Guide).

## Running

Download your platform's archive from [Releases](https://github.com/new-coke/viblivion/releases). Each has a
VIBLIVION-README.txt with the steps. Windows, Linux and macOS need Vulkan 1.2; the Switch renders on deko3d.

- Windows: extract into your Oblivion folder and run Oblivion64.exe.
- macOS 13.3 or newer: extract into a folder holding the game's Data, run xattr -dr com.apple.quarantine on that folder
  once, then double-click Oblivion64.
- Linux: extract into your Oblivion folder and run ./Oblivion64. Needs glibc 2.35 or newer (Ubuntu 22.04, Debian 12,
  Fedora 36).
- Switch: extract to the SD card root and copy your Data folder to /switch/oblivion/Data. Launch from the Homebrew
  Menu, opened by holding R while starting a game.

Saves, Oblivion.ini and Plugins.txt are the original game's: My Games\Oblivion on Windows, and on Linux the Steam Proton
prefix of a Steam install. Elsewhere they go in the game folder. A folder an earlier build made
(~/.local/share/viblivion, macOS ~/Library/Application Support/viblivion) is still used, and VIBLIVION_USER_DIR
overrides all of these.

## Settings

Most settings change in-game, in the Video and Controls menus. Oblivion.ini keys added by the port:

- [Display] iMaxFPS=0: frame cap, 0 for none
- [Display] bShowFPS=0: show rolling FPS and average frame time in the top-right corner
- [Display] iRefreshRate=0: fullscreen refresh rate in Hz, 0 for the driver default
- [Display] bNativeResolution=1: render at the display's own resolution
- [Display] iSceneScale=100: resolution scale in percent
- [Display] bAdaptiveResolution=0: lower the resolution scale to hold the frame rate
- [Display] fAdaptiveTargetFPS=0: frame rate adaptive resolution holds, 0 for iMaxFPS or else 60
- [Display] iAdaptiveMinScale=60: lowest resolution scale adaptive resolution drops to
- [Display] iUIScale=100: interface size in percent, 75 to 150
- [Display] bShowStats=0: performance overlay, toggled with L + R + Minus on a pad
- [Display] bFSR=0: upscale a scaled scene with AMD FSR instead of bilinear filtering; Switch only, on in its preset
- [Display] iFSRQuality=0: FSR mode, 0 sharpening over a bilinear upscale (about 1 ms a frame), 1 FSR 1's
  edge-adaptive upscale too (about 5 ms, a little more detail); Switch only
- [Display] fFSRSharpness=0.2: FSR sharpening in stops, 0 the sharpest; Switch only
- [Controls] fJoystickLookSensitivity=0.002: stick look sensitivity, apart from the mouse's
- [Controls] fJoystickLookAccelStart=0.5, fJoystickLookAccelTime=0.4: stick look starts at half speed and reaches
  full speed after 0.4 seconds; a time of 0 turns it off
- [Controls] bSwapJoystickLookAxes=0: swap look axes on a joystick that reports them the other way round
- [Controls] bAnalogMovement=1: move at the stick's angle, 0 for the original 8 directions
- [Controls] iConsoleKey=41: the console's key as a DirectInput code (41 is the key left of 1)
- [Controls] iPadGlyphs=0: whose button glyphs show, 0 for the controller's own, 1 Xbox, 2 PlayStation, 3 Nintendo,
  4 Steam Deck
- [Controls] MenuTransferOne=001DFF04, MenuTransferAll=002AFF05, MenuDropOne=001DFF08, MenuDropAll=0038FF05: the
  item shortcut modifiers as keyboard, mouse and controller bytes (FF unbound); set in Options > Controls
- [HAVOK] bPhysicsInterpolation=1: fixed-step physics drawn with interpolation, when iUpdateType=0

Controls bound to a raw joystick are stored in the same [Controls] values, in the first byte. Language packs can
translate the port's Controls menu texts in Data\Menus\strings.xml, under keys starting with an underscore.

On Switch, bNativeResolution is 0 and bAdaptiveResolution 1, plus:

- [Switch] bAutoResolution=1: 720p handheld, 1080p docked
- [Switch] iRenderScale=100: percent of that resolution
- [Switch] iHandheldGpuMHz=460: handheld GPU clock

Environment variables the port reads, apart from developer-only ones:

- VIBLIVION_USER_DIR: the folder holding saves, Oblivion.ini and Plugins.txt, in place of the one named above
- VIBLIVION_VOICE_DEBUG=1: log the voice files the lookup tries (DebugView on Windows, stderr on Linux and macOS,
  viblivion.log on Switch)

## Credits

- [new-coke](https://github.com/new-coke), viblivion's founder and main developer.
- [gnarlyman](https://github.com/gnarlyman) and [EchoEclipseWolf](https://github.com/EchoEclipseWolf), the project's
  other main developers.
- Everyone else who has contributed a fix or reported a bug.
