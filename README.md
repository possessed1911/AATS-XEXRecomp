# America's Army: True Soldiers - XEX Recomp

An unofficial native PC port of the Xbox 360 version of *America's Army: True Soldiers* (Title ID `0x55530808`), with extended graphics options and other enhancements.

This port was created using the [Xbox 360 XEX Recomp](https://github.com/TGP482/Xbox360XEXRecomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Installation

- Put your game files in the `assets` folder. This can be an ISO, or the extracted data files. An optional title update package (`TU_...`) can also be placed in `assets`.
- Run `aa_ts.exe`. The first start compiles the game's code for your PC, this only happens once.
- Recomp settings can be adjusted in `settings.toml` beside the exe.

## Features

### Display
- **Display Modes** - Fullscreen, Borderless, and Windowed modes (`F10` opens the in-game settings overlay).
- **Render Resolution Scaling** - Arbitrary render resolution scaling (720p, 1080p, 1440p, 2160p, or custom percentage).
- **Frame Rate & Sync** - Toggleable VSync and configurable FPS cap (Unlimited, Display Refresh, 30–240 FPS).
- **HDR10 Output** - Native HDR10 (`R10G10B10A2` PQ BT.2020) swapchain and tone-mapping integration when Windows HDR is active, with adjustable peak brightness and paper white nits.

### Graphics
- **Direct3D 12 Backend** - Multi-threaded D3D12 command recording, async shader compilation, MSAA, and forced anisotropic texture filtering.
- **Custom Textures & Dumping** - Supports texture replacements (`textures\replacement\`) and texture dumping (`textures\dumps\`).
- **Performance Profiler** - Built-in frame/GPU/CPU breakdown overlay and logging toggleable from the `F10` menu.

### Controller & Input
- **Mouse & Keyboard** - Raw mouse aim with configurable sensitivity, ADS sensitivity, aim response floor, Y-invert, and `F9` mouse-capture toggle.
- **Controllers** - Supports Xbox, PlayStation, and Switch controllers with hot plugging and rumble.

### General
- **System Link / LAN** - LAN multiplayer with configurable local adapter IP (`lan_ip`) and direct join IP (`join_ip`), plus gamertag customization.
- **Achievements** - Parses Xbox 360 achievement definitions directly from the game executable and displays unlock toast notifications.
- **Audio** - XAudio2 output with Stereo, Surround, and Mono support, plus optional pause on focus loss.
- **Title Updates** - Optional Xbox 360 title update package (`TU_...`) support when placed in `assets`, applying the delta patch and mounting its files as `update:`.

### Miscellaneous
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit
- **GPU** with support for Direct3D 12

## Building

### 1. Clone the Repository
Clone this repository using [Git](https://git-scm.com/).

### 2. Add the Required Game Files
Place your extracted game data files in the `assets` folder. `default.xex` must be there, with the game's folders beside it.

### 3. Install Dependencies
Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows** (`build.bat` offers to add the last two).

### 4. Build the Project
Run `build.bat`. The first build recompiles the game and takes a while. The exe is written to `out\build\release`.

## Credits

- [Xbox 360 XEX Recomp](https://github.com/TGP482/Xbox360XEXRecomp), the recompiler and runtime this is built on.
- [toml++](https://github.com/marzer/tomlplusplus) for the configs, [Dear ImGui](https://github.com/ocornut/imgui) for the settings overlay and [SDL](https://github.com/libsdl-org/SDL) for the window, input and controllers.
