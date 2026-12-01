**Virtua Cop 3** (Sega Chihiro, 2003) statically recompiled to native code for **Windows**. No emulator: the arcade game's code is translated to native x86-64 code and draws with Vulkan.

| Platform | Download |
| --- | --- |
| Windows 10/11, x64 | `VC3Recomp-v0.2.0-Windows.zip` |

(The Steam Frame / SteamVR build is [v0.1.0](https://github.com/lialan/chihiro-recomp/releases/tag/v0.1.0).)

**The game itself is not included.** You need one file of your own: the Chihiro "Xbox-compatible" repack

| File | Size | SHA-256 |
| --- | --- | --- |
| `Virtua Cop 3.squashfs` | 364,109,824 bytes | `34bdaf7234f488030584aa4d9f3e3c3241d5aeb17463f3ef090d4a0f40dcec4a` |

There is nothing to unpack or build: the first time you start the game it asks for that file, checks it, and unpacks it into its own data folder (about 480 MB). Later starts go straight to the game, and you can delete or move the `.squashfs` afterwards. Any other file or version is refused.

## Install

`VC3Recomp.exe` is the whole program (one file, nothing to install). Put it anywhere, run it and choose `Virtua Cop 3.squashfs` when asked (or drag the file onto `VC3Recomp.exe`). Needs a GPU with Vulkan 1.1 and an up-to-date driver. If SmartScreen warns about an unrecognized app, click *More info* → *Run anyway*.

## Play

| | |
| --- | --- |
| Mouse | aim |
| Left button | fire |
| Right button | reload |
| Middle button | the gun's CHANGE button |
| Space | the cabinet's foot pedal |
| 5 / 6 | coin, player 1 / 2 |
| 1 / 2 | start, player 1 / 2 |
| F2 / F1 | test / service |
| F11 or Alt+Enter | fullscreen |

The window's **Display** menu sets the **internal resolution** (1x = the arcade's 640×480, 1.5x, 2x, 3x, 4x), the aspect ratio (**16:9 by default**: the 3D view extends into the sides and the HUD moves to the edges; 4:3 is available), the frame rate (60, or 120 with motion-interpolated frames) and fullscreen. The **Controls** menu rebinds the keys.

> [!NOTE]
> Your settings and saved cabinet data are stored separately from the game, so a later version can replace this one and keep them.

| | |
| --- | --- |
| Game (imported) | `%LOCALAPPDATA%\VC3\game` |
| Log of the last run | `%LOCALAPPDATA%\VC3\vc3.log` |

To import the game again, delete the `game` folder and start the app.

## Tested on

- **Windows 11**, AMD Ryzen 7 8845HS with Radeon 780M graphics, 1920×1080 fullscreen: FPS_TABLE

Known issue: the first time a scene is seen its shaders are compiled, which can cause short hitches. They are cached, so later runs are smooth.

Built from [`games/vc3`](https://github.com/lialan/chihiro-recomp/tree/vc3-v0.2.0/games/vc3) on the [lialan/xboxrecomp](https://github.com/lialan/xboxrecomp) toolkit; the same Windows runtime as [The House of the Dead III v0.1.0](https://github.com/lialan/chihiro-recomp/releases/tag/hotd3-v0.1.0), with its later Windows fixes (desktop texture cache). Bundled: SDL2, zstd, zlib; their licences are in `licenses/`.
