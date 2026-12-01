First release of **The House of the Dead III** (Sega Chihiro, 2002) statically recompiled to native code for **Windows** and **macOS**. No emulator: the arcade game's code is translated to native x86-64 / Apple Silicon code and draws with Vulkan.

| Platform | Download |
| --- | --- |
| Windows 10/11, x64 | `HOTD3Recomp-v0.1.0-Windows.zip` |
| macOS 13+, Apple Silicon | `HOTD3Recomp-v0.1.0-macOS.zip` |

**The game itself is not included.** You need one file of your own: the Chihiro "Xbox-compatible" repack

| File | Size | SHA-256 |
| --- | --- | --- |
| `House Of the Dead 3.squashfs` | 331,288,576 bytes | `5b24985d649b4ccf9e486d8de12bf4b6508fe88740c64c9bf472bed0667308c3` |

There is nothing to unpack or build: the first time you start the game it asks for that file, checks it, and unpacks it into its own data folder (about 360 MB). Later starts go straight to the game, and you can delete or move the `.squashfs` afterwards. Any other file or version is refused.

## Install

**Windows:** `HOTD3Recomp.exe` is the whole program (one file, nothing to install). Put it anywhere, run it and choose `House Of the Dead 3.squashfs` when asked (or drag the file onto `HOTD3Recomp.exe`). Needs a GPU with Vulkan 1.1 and an up-to-date driver. If SmartScreen warns about an unrecognized app, click *More info* → *Run anyway*.

**macOS:** unzip and move `HOTD3Recomp.app` to Applications. The app is not notarized: the first time, macOS refuses to open it. Open *System Settings* → *Privacy & Security*, click *Open Anyway* next to HOTD3Recomp, then open it again (or run `xattr -dr com.apple.quarantine /Applications/HOTD3Recomp.app`). Choose `House Of the Dead 3.squashfs` when asked.

## Play

| | |
| --- | --- |
| Mouse | aim |
| Left button | fire |
| Right button | reload |
| 5 / 6 | coin, player 1 / 2 |
| 1 / 2 | start, player 1 / 2 |
| F2 / F1 | test / service |
| F11 or Alt+Enter | fullscreen |

The **Display** menu (the menu bar on macOS, the window's menu on Windows) sets the **internal resolution** (1x = the arcade's 640×480, 1.5x, 2x, 3x, 4x), the aspect ratio (**16:9 by default**: the 3D view extends into the sides and the HUD moves to the edges; 4:3 is available), the frame rate (60, or 120 with motion-interpolated frames) and fullscreen. The **Controls** menu rebinds the keys.

> [!NOTE]
> Your settings and saved cabinet data are stored separately from the game, so a later version can replace this one and keep them.

| | Windows | macOS |
| --- | --- | --- |
| Game (imported) | `%LOCALAPPDATA%\HOTD3\game` | `~/Library/Application Support/hotd3/game` |
| Log of the last run | `%LOCALAPPDATA%\HOTD3\hotd3.log` | `~/Library/Logs/hotd3/hotd3.log` |

To import the game again, delete the `game` folder and start the app.

## What's in v0.1.0

- The whole arcade game: attract, coin and start, the chapters, movies, sound and the gun, at the arcade's 60 fps.
- 16:9 widescreen by default; 4:3 in the Display menu.
- Built from [`games/hotd3`](https://github.com/lialan/vc3-recomp/tree/hotd3-v0.1.0/games/hotd3) of this repository, on the [lialan/xboxrecomp](https://github.com/lialan/xboxrecomp) toolkit. Both draw with Vulkan (macOS through the bundled MoltenVK). Bundled: SDL2, zstd (Windows), the Vulkan loader, MoltenVK and 7-Zip (macOS); their licences are in `licenses/`.

## Tested on

- **Windows 11**, AMD Ryzen 7 8845HS with Radeon 780M graphics, 1920×1080 fullscreen: a steady 60 fps at 1x, 1.5x and 2x internal resolution through chapter 1.
- **macOS 27**, Apple M4 Pro: 57–60 fps at 1x, 1.5x and 2x.

Known issue: the first time a scene is seen its shaders are compiled, which can cause short hitches (down to ~50 fps for a moment). They are cached, so later runs are smooth.
