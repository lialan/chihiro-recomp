**The House of the Dead III** (Sega Chihiro, 2002), statically recompiled to native code for **Windows** and **macOS**. There's no emulator: the arcade game's code runs as native x86-64 / Apple Silicon code and draws with Vulkan.

| Platform | Download |
| --- | --- |
| Windows 10/11, x64 | `HOTD3Recomp-v0.2.2-Windows.zip` |
| macOS 13+, Apple Silicon | `HOTD3Recomp-v0.2.2-macOS.zip` |

**The game itself is not included.** You need **one** of these files of your own:

| File | Size | SHA-256 |
| --- | --- | --- |
| `House Of the Dead 3.squashfs` | 331,288,576 bytes | `5b24985d649b4ccf9e486d8de12bf4b6508fe88740c64c9bf472bed0667308c3` |
| `gdx-0001.chd` (MAME's image of the arcade disc) | 371,014,009 bytes | `8567fac3c6e24ba56a201d6cbb3c410f70d4b08a2aa69b98bf59a0845ba0bd48` |

The first start asks for the file, checks it and unpacks it once. After that the game starts directly, and you can delete the file. Any other file is refused. Settings, saves and the imported game from earlier versions are kept.

## What's new in v0.2.2

- **Windows: no more crash on the way into Chapter 1.** The Windows build used more and more memory as the game loaded textures: on a Radeon 780M it reached 7.6 GB after seven minutes. On a PC with 8 GB of memory that ran out around Daniel's bed cutscene and the game closed (`ucrtbase.dll`, exception `0xC0000409`). The same run now stays at about 1.5 GB, at a steady 60 fps. Every Windows player benefits; macOS also uses a little less.
- **Rooms in the Fool and Death stages are no longer black.** Walls, floors and ceilings lit by a projected light were not drawn at all.
- **Enemies lit by a projected light are no longer dark or invisible**, including the Fool.
- **The Test button opens the game's GAME TEST MENU** instead of restarting the game (*Arcade* → *Test Button*, or F2).
- **Controls → Hide Mouse Cursor** hides the system cursor over the game (for light guns; `hide_cursor=1`).
- **16:9: moving text keeps its size.** Scrolling and sliding text (the staff roll, captions, "Skip with Start Button") no longer jumps between widths.

Still open from the reports (not reproduced here): music dropping out, slowdown in the second stage, a frame of the boss while loading, and loads slower than the arcade. If you see one, please attach `%LOCALAPPDATA%\HOTD3\hotd3.log` (`~/Library/Logs/hotd3/hotd3.log` on macOS) to the issue: it names the cause of any stop, which `xbox_kernel.log` does not.

The alternate endings follow the arcade's rule, which counts credits, not score: one player must finish on fewer than 3 credits (two players, fewer than 4).

## New in v0.2.1

- **Auto Reload.** *Controls* → *Auto Reload* (off by default): when a player's gun is empty, it reloads by itself, for both players and with a mouse, a light gun. It reads the game's own ammo count, so it reloads only when the gun is really empty. Setting: `auto_reload=1`.
- **Every switch in the menus.** *Controls* now also turns **Light Guns** (two guns, two players; Windows), **Recoil and Rumble** and **MAME Outputs** on and off while you play. A new **Arcade** menu inserts coins for player 1 and 2, presses the **Test** button (the game's operator menu, where difficulty, lives and free play are set) and the **Service** button, and turns **Sound** on or off (from the next start; `sound=0`).
- **macOS:** *Display* → *Light Gun Border* is now in the menu. The v0.2.0 notes said it was, but it was only in the settings file.

## Light guns (new in v0.2.0)

- **Light guns aim and fire.** Any gun that works as a mouse (Sinden, AimTrak, GUN4IR, OpenFIRE, Retro Shooter RS3 Reaper, Blamcon, a Wii remote on a DolphinBar, …) plays like the arcade gun. Pull the trigger off the screen, or press the gun's right button, to reload.
- **Two guns, two players** (Windows). Each gun is read on its own. A gun that names its player (OpenFIRE, GUN4IR and Blamcon say P1/P2) becomes that player; any other gun becomes the next free player when its trigger is first pulled. An ordinary mouse is never mistaken for a gun.
- **Recoil and rumble follow the game itself.** Recoil fires on a shot the game actually counts, not on every trigger pull, so there's no recoil on an empty gun or a reload. Rumble fires when your player is hit.
  - **GUN4IR, OpenFIRE, RS3 Reaper and Blamcon:** driven directly over their USB serial port, found automatically.
  - **Sinden, and any gun MAMEHooker, OutputHooker or QMamehook drives:** through **MAME network outputs** on `127.0.0.1:8000`. The game name is `hotd3`; the outputs include `P1_CtmRecoil` / `P2_CtmRecoil` (a shot), `P1_Damaged` / `P2_Damaged` (a hit), `P1_Ammo`, `P1_Life` and the start lamps.
- **Sinden border:** *Display* → *Light Gun Border* draws the white frame Sinden guns need to find the screen. Play in fullscreen.
- **macOS:** a gun aims and fires as player 1 (it's read as the mouse). Recoil works if you name the gun's serial port (`gun1_port=/dev/cu.usbmodem…`), or through MAME network outputs.

Settings go one per line in the settings file (`%LOCALAPPDATA%\HOTD3\settings` on Windows, `~/Library/Application Support/HOTD3/settings` on macOS):

| Setting | Meaning |
| --- | --- |
| `gun1_port=COM5` / `gun2_port=COM6` | the gun's serial port for player 1 / 2; `blamcon:COM7` for a Blamcon; `auto` (default) finds it; `off` for none |
| `recoil=0` | nothing is sent to serial guns |
| `gun_netout=0` | no MAME network outputs (`gun_netout_port=8001` moves them) |
| `lightguns=0` | guns are read as the mouse only (player 1) |
| `gun_border=2` | the Sinden border's width, 2% of the screen height (`0`: none) |
| `auto_reload=1` | an empty gun reloads itself (*Controls* → *Auto Reload*) |
| `sound=0` | no sound, from the next start (*Arcade* → *Sound*) |

The bundled `README.txt` has the same list.

## Run

**Windows:** unzip and run `HOTD3Recomp.exe`, the whole program. Choose `House Of the Dead 3.squashfs` or `gdx-0001.chd` when asked, or drag the file onto the exe. It needs a GPU with a Vulkan driver (any recent NVIDIA, AMD or Intel driver). If SmartScreen warns, click *More info* → *Run anyway*.

**macOS:** unzip and move `HOTD3Recomp.app` to Applications. The app isn't notarized, so the first start needs *System Settings* → *Privacy & Security* → *Open Anyway* (or run `xattr -dr com.apple.quarantine /Applications/HOTD3Recomp.app`). Then choose the `.squashfs` or the `.chd` when asked.

| | |
| --- | --- |
| Mouse or light gun | aim |
| Left / right button | fire / reload |
| 5 / 6 | coin, player 1 / 2 |
| 1 / 2 | start, player 1 / 2 |
| F2 / F1 | test / service |
| F11 or Alt+Enter | fullscreen |

The **Display** menu sets the internal resolution (1x = 640×480, 1.5x, 2x, 3x, 4x), the aspect ratio (16:9 by default; 4:3 is also available), the frame rate, fullscreen and the light-gun border. The **Controls** menu has Auto Reload, the light-gun switches and the key bindings. The **Arcade** menu inserts coins, presses Test and Service, and switches Sound.

| | Windows | macOS |
| --- | --- | --- |
| Game (imported) | `%LOCALAPPDATA%\HOTD3\game` | `~/Library/Application Support/hotd3/game` |
| Settings | `%LOCALAPPDATA%\HOTD3\settings` | `~/Library/Application Support/HOTD3/settings` |
| Log of the last run | `%LOCALAPPDATA%\HOTD3\hotd3.log` | `~/Library/Logs/hotd3/hotd3.log` |

To import again, delete the `game` folder and start the app.

## Build from source

The repository contains no game code or data. A build lifts the game's own program (`hod3xb.xbe`, from your copy) to C, then compiles it with the shared Chihiro runtime.

**1. Get the code and tools.** You need git, CMake, Ninja, Python 3 and `glslc` (from the Vulkan SDK, or `brew install shaderc`).

```bash
git clone --recursive https://github.com/lialan/chihiro-recomp.git
cd chihiro-recomp
python3 -m venv .venv && .venv/bin/pip install capstone
```

**2. Point it at the game folder** (the one holding `hod3xb.xbe`, `FS/` and `MVI/`). The easiest one is the folder a release imported into (see *Run*), or unpack the `.squashfs` yourself (`unsquashfs -d hotd3-game "House Of the Dead 3.squashfs"`).

```bash
export HOTD3_GAME_DIR="$HOME/Library/Application Support/hotd3/game"
```

**3. Analyze and lift** (a few minutes; writes `games/hotd3/generated`, which is never committed). `lift.sh` refuses any XBE other than the one this port is made from.

```bash
scripts/analyze.sh hotd3
scripts/lift.sh hotd3
```

**4. Build a package:**

| Target | Command | Output |
| --- | --- | --- |
| Windows (cross-compiled with MinGW-w64 from macOS or Linux, or in MSYS2 UCRT64) | `scripts/build-windows.sh hotd3 --no-lift` | `build-win64/HOTD3Recomp-v<ver>-Windows.zip` |
| macOS app | `scripts/package-macos.sh hotd3 0.2.2` | `build-mac-release/HOTD3Recomp-v0.2.2-macOS.zip` |
| quick native build (macOS, Linux) | `cmake -S . -B build -G Ninja -DCHIHIRO_RENDERER=vulkan -DCHIHIRO_GAMES=hotd3 && cmake --build build --target hotd3` | `build/hotd3`, run as `build/hotd3 "$HOTD3_GAME_DIR"` |

Each script's header lists its dependencies: the Windows build needs a MinGW UCRT prefix with SDL2, zstd, zlib and the Vulkan headers/loader (`WIN64_DEPS`); the macOS package needs SDL2 and Vulkan-Loader built for macOS 13 (`MACOS_DEPS`) and the zstd source (`ZSTD_SRC`). Set `CHIHIRO_VERSION=0.2.2` for the Windows build's version.

## Tested on

- **Memory** (v0.2.2), Windows 11 with a Radeon 780M, the same scripted seven-minute game from a fresh save: 7.6 GB and still climbing with v0.2.1; about 1.4 GB, level, at 60 fps with this release's exe. Not yet tried on an 8 GB PC.
- **The Fool's cage and the dark enemies** (v0.2.2), in frames dumped from scripted games on macOS: the room and the Fool are drawn and lit; stages 1, 2, 3 and 5 drop no draws.
- **Auto reload** (v0.2.1), in scripted games on macOS that fire and never reload, aim held on the screen: with it on, the gun refills 0.16 s after it empties, every time; with it off, it stays empty until the player is next hit. The switches are checked by a unit test that turns recoil and the MAME outputs off and back on mid-game. The menus build on Windows and macOS but were not clicked through by hand.
- **Light guns**, without physical guns: scripted two-player games register both players' shots, with recoil and rumble at the right moments, on a stand-in serial gun and a MAME-outputs client (macOS); the two-gun reader on Windows 11 with injected input; gun detection and player assignment on Linux with virtual guns. **Not yet tried with a real light gun.** Sinden's recoil through MAME outputs is reported by its users but unconfirmed here; its own recoil-on-trigger works either way.
- **Import:** both files unpack to the same 36 files on Windows 11 (x64) and macOS (Apple Silicon).
- **Play:** game speed is unchanged from v0.1.1, which held a steady 59–60 fps on Windows 11 with a Radeon 780M at 1x–2x and on an Apple M4 Pro at 2x.

Built from [`games/hotd3`](https://github.com/lialan/chihiro-recomp/tree/hotd3-v0.2.2/games/hotd3) on the [lialan/xboxrecomp](https://github.com/lialan/xboxrecomp) toolkit. The light-gun code is in [`runtime/src/host`](https://github.com/lialan/chihiro-recomp/tree/hotd3-v0.2.2/runtime/src/host) (`lightgun_input.c`, `gun_feedback.c`, `gun_serial.c`, `gun_netout.c`). Third-party licences are in each download's `licenses/`.
