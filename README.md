# Wanna play America's Army 2 online? check this project: https://aao25.com/
# America's Army: True Soldiers - XEX Recomp

An unofficial native PC port of the Xbox 360 version of *America's Army: True Soldiers* (Title ID `0x55530808`), with extended graphics options and other enhancements.

This port was created using the [Xbox 360 XEX Recomp](https://github.com/TGP482/Xbox360XEXRecomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Installation

- Download the latest release (`aa_ts.zip`) from the [Releases](https://github.com/possessed1911/AATS-XEXRecomp/releases) page and extract it.
- Put your game files in the `assets` folder. This can be an ISO, or the extracted data files. An optional title update package (`TU_...`) can also be placed in `assets`.
- Run `aa_ts.exe`. The first start compiles the game's code for your PC, this only happens once.
- Recomp settings can be adjusted in `settings.toml` beside the exe or in-game via `F10`.

## Features

### Display
- **Display Modes** - Fullscreen, Borderless, and Windowed modes (`F10` opens the in-game settings overlay).
- **Live Renderer Switching** - Switch between `Auto`, `Direct3D 12`, `Direct3D 11`, and `Vulkan` live from the `F10` overlay menu (with automatic fallback if a renderer fails or loses the GPU).
- **Output & Render Resolution** - Configurable output resolution (`Desktop`, `720p`, `1080p`, `1440p`, `2160p`) and independent render resolution scaling (`720p`, `1080p`, `1440p`, `2160p`, or custom percentage).
- **AMD FSR 1.02** - Built-in AMD FidelityFX Super Resolution 1.02 (EASU spatial upscaling + RCAS sharpening up to `120%`) across Direct3D 12, Direct3D 11, and Vulkan in both SDR and HDR10.
- **Pre-HUD Post-Processing** - Configurable camera-rotation Motion Blur (`0–100%`, default `10%`) and ADS Depth of Field (`0–100%`, default `15%`) applied before the 2D HUD so crosshairs and menus remain sharp.
- **Frame Rate & Sync** - Toggleable VSync and configurable FPS cap (Unlimited, Display Refresh, 30–240 FPS).
- **HDR10 Output** - Native HDR10 (`R10G10B10A2` PQ BT.2020) swapchain and tone-mapping integration on Direct3D 12, Direct3D 11, and Vulkan when Windows HDR is active, with adjustable peak brightness and paper white nits.

### Graphics
- **Direct3D 12, Direct3D 11 & Vulkan Backends** - Native Direct3D 12, Direct3D 11, and Vulkan backends with full visual parity, cross-frame static VRAM geometry caching, hardware MSAA resolves, 2-stage Vogel-disk shadow PCF, live-toggleable Async Shaders, stacked 2D texture arrays, MSAA (`Off` / `2x` / `4x` / `8x`), and forced anisotropic texture filtering (`Off` / `2x` / `4x` / `8x` / `16x`).
- **Custom Textures & Dumping** - Supports texture replacements (`textures\replacement\`) and texture dumping (`textures\dumps\`).
- **Performance Profiler** - Built-in frame/GPU/CPU breakdown and per-pass GPU timestamps (shadow cascades, main scene, resolves, post-processing, present) across all three renderers, toggleable from the `F10` menu.

### Controller & Input
- **Mouse & Keyboard** - Raw 1:1 mouse aim (linear curve, high-FPS ADS support) with calibrated `0.01–3.00` Mouse & ADS sensitivity sliders (`1.00` = `0.022°/count`, defaults `2.00` / `1.00`), aim response floor, Y-invert, and `F9` mouse-capture toggle.
- **Controllers** - Supports Xbox, PlayStation, and Switch controllers with hot plugging and rumble.

### General
- **System Link / LAN** - LAN multiplayer with configurable local adapter IP (`lan_ip`) and direct join IP (`join_ip`), plus gamertag customization.
- **Achievements** - Parses Xbox 360 achievement definitions directly from the game executable and displays unlock toast notifications.
- **Developer Console** - Press `F2` to toggle the built-in developer console (see [CHEATS.md](CHEATS.md)).
- **Audio** - XAudio2 output with Stereo, Surround, and Mono support, plus optional pause on focus loss.
- **Title Updates** - Optional Xbox 360 title update package (`TU_...`) support when placed in `assets`, applying the delta patch and mounting its files as `update:`.

### Miscellaneous
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.

## Controls (Xbox 360 Configuration A)

| Input | Action (Xbox 360 Mapping) |
| :--- | :--- |
| `W / A / S / D` | Move (Left Stick) |
| `Mouse` | Aim / View (Right Stick) |
| `Left Click` | Shoot (Right Trigger) |
| `Right Click` | Focus / Scope (Left Trigger) |
| `Middle Click` / `V` | Adjust Scope (R3) |
| `Q` / `E` | Lean Left / Right (LB + Stick) |
| `Alt` / `Mouse4` | Lean Modifier (LB) |
| `C` / `X` / `Ctrl` | Change Stance — Crouch / Prone (RB) |
| `F` / `Space` | Perform Action (Y) |
| `R` / `Enter` | Reload Weapon / Accept (A) |
| `Mouse Wheel` / `Z` / `Backspace` | Select Previous Weapon / Cancel (B) |
| `H` / `Mouse5` | Toggle Leader Chat (X) |
| `Shift` | Sprint (L3) |
| `1` / `Up Arrow` | Select Primary / Up (D-Pad Up) |
| `2` / `Down Arrow` | Select Secondary / Down (D-Pad Down) |
| `3` / `Left Arrow` | Select Grenade / Left (D-Pad Left) |
| `4` / `G` / `Right Arrow` | Select Grenade / Right (D-Pad Right) |
| `Esc` / `P` | Menu / Pause (Start) |
| `Tab` | Intel Map (Back) |
| `T` | Voice Push-to-Talk |
| `F2` | Toggle Developer Console |
| `F9` | Toggle Mouse Capture |
| `F10` | Toggle Settings Overlay |

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit
- **GPU** with support for Direct3D 12, Direct3D 11 (Feature Level 11.0), or Vulkan 1.3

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
