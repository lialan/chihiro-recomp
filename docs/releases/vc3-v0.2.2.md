**Virtua Cop 3** (Sega Chihiro, 2003), statically recompiled to native code for **Windows**, **macOS** and **Steam Frame** (VR and flat). There's no emulator: the arcade game's code runs as native code and draws with Vulkan.

| Platform | Download |
| --- | --- |
| Windows 10/11, x64 | `VC3Recomp-v0.2.2-Windows.zip` |
| macOS 13+, Apple Silicon | `VC3Recomp-v0.2.2-macOS.zip` |
| Steam Frame (SteamOS, VR + flat) | `VC3Recomp-v0.2.2-SteamFrame.tar.gz` |

**The game itself is not included.** You need **one** of these files of your own:

| File | Size | SHA-256 |
| --- | --- | --- |
| `Virtua Cop 3.squashfs` | 364,109,824 bytes | `34bdaf7234f488030584aa4d9f3e3c3241d5aeb17463f3ef090d4a0f40dcec4a` |
| `gdx-0003a.chd` (MAME's image of the arcade disc, revision A) | 872,554,878 bytes | `0d2317a6dc746b20676b345a56181fd19b2f89f829deb1191542d167b815f3eb` |

The first start checks the file and unpacks it once. After that the game starts directly, and you can delete the file. Any other file is refused, including `gdx-0003b.chd` (revision B is a newer build than the one this port is made from). Settings, saves and the imported game from earlier versions are kept.

## What's new in v0.2.2

- **Windows: memory no longer grows while you play.** The Windows build used more and more memory as the game loaded textures, gigabytes over a mission on AMD graphics, enough to close the game on a PC with 8 GB. It now stays around 2 GB. macOS also uses a little less.
- **The Test button opens the game's operator menu** instead of restarting the game (*Arcade* → *Test Button*, or F2).
- **Controls → Hide Mouse Cursor** hides the system cursor over the game (for light guns; `hide_cursor=1`).
- **16:9: moving text keeps its size.** Scrolling and sliding text no longer jumps between widths.
- Two renderer fixes found in The House of the Dead III also apply here: surfaces lit by a projected light are drawn, and textures that clamp to their border are no longer skipped.

## New in v0.2.1

- **Auto Reload.** *Controls* → *Auto Reload* (off by default): when a player's gun is empty, it reloads by itself, for both players and with a mouse, a light gun, a gamepad or a VR controller. It reads the game's own ammo count, so it reloads only when the gun is really empty. Setting: `auto_reload=1` (`VC3_AUTO_RELOAD=1` in the Steam Frame's `env.txt`).
- **Every switch in the menus.** *Controls* now also turns **Light Guns** (two guns, two players; Windows), **Recoil and Rumble** and **MAME Outputs** on and off while you play. A new **Arcade** menu inserts coins for player 1 and 2, presses the **Test** button (the game's operator menu, where difficulty, lives and free play are set) and the **Service** button, and turns **Sound** on or off (from the next start; `sound=0`).
- **macOS:** *Display* → *Light Gun Border* is now in the menu. The v0.2.0 notes said it was, but it was only in the settings file.
- **16:9: the hit flash covers the whole screen.** When you were hit, the washed-out, cracked-glass picture filled only the 4:3 middle while the game carried on at the sides. It now spans the full width.

## Light guns (new in v0.2.0)

- **Light guns aim and fire.** Any gun that works as a mouse (Sinden, AimTrak, GUN4IR, OpenFIRE, Retro Shooter RS3 Reaper, Blamcon, a Wii remote on a DolphinBar, …) plays like the arcade gun. Pull the trigger off the screen, or press the gun's right button, to reload. The middle button is the gun's CHANGE button, and Space is still the foot pedal.
- **Two guns, two players** (Windows, and the Steam Frame's flat game). Each gun is read on its own. A gun that names its player (OpenFIRE, GUN4IR and Blamcon say P1/P2) becomes that player; any other gun becomes the next free player when its trigger is first pulled. An ordinary mouse is never mistaken for a gun.
- **Recoil and rumble follow the game itself.** Recoil fires on a shot the game actually counts, not on every trigger pull, so there's no recoil on an empty gun or a reload. Rumble fires when your player is hit.
  - **GUN4IR, OpenFIRE, RS3 Reaper and Blamcon:** driven directly over their USB serial port, found automatically.
  - **Sinden, and any gun MAMEHooker, OutputHooker or QMamehook drives:** through **MAME network outputs** on `127.0.0.1:8000`. The game name is `vcop3`; the outputs include `P1_CtmRecoil` / `P2_CtmRecoil` (a shot), `P1_Damaged` / `P2_Damaged` (a hit), `P1_Ammo`, `P1_Life` and the start and pedal lamps.
- **Sinden border:** *Display* → *Light Gun Border* draws the white frame Sinden guns need to find the screen. Play in fullscreen.
- **macOS:** a gun aims and fires as player 1 (it's read as the mouse). Recoil works if you name the gun's serial port (`gun1_port=/dev/cu.usbmodem…`), or through MAME network outputs.
- **Steam Frame (flat game):** guns are read through `/dev/input`, so the user must be in the `input` group. Options go in `env.txt` as `VC3_GUN1_PORT=/dev/ttyACM0`, `VC3_RECOIL=0`, `VC3_GUN_BORDER=2` and so on.

Settings go one per line in the settings file (`%LOCALAPPDATA%\VC3\settings` on Windows, `~/Library/Application Support/VC3/settings` on macOS):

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

**Windows:** unzip and run `VC3Recomp.exe`, the whole program. Choose `Virtua Cop 3.squashfs` or `gdx-0003a.chd` when asked, or drag the file onto the exe. It needs a GPU with a Vulkan driver (any recent NVIDIA, AMD or Intel driver). If SmartScreen warns, click *More info* → *Run anyway*.

**macOS:** unzip and move `VC3Recomp.app` to Applications. The app isn't notarized, so the first start needs *System Settings* → *Privacy & Security* → *Open Anyway* (or run `xattr -dr com.apple.quarantine /Applications/VC3Recomp.app`). Then choose the `.squashfs` or the `.chd` when asked.

**Steam Frame:**
1. In Desktop Mode, unpack the tarball to e.g. `~/Games/VC3Recomp`, and put `Virtua Cop 3.squashfs` or `gdx-0003a.chd` in that folder (or in `~/Downloads`).
2. In Steam, add `launch.sh` (VR) and/or `launch-flat.sh` (flat) as Non-Steam Games. The first start imports the file; the bundled `README.txt` lists the VR and gamepad controls.

| | |
| --- | --- |
| Mouse or light gun | aim |
| Left / right button | fire / reload |
| Middle button | the gun's CHANGE button |
| Space | the cabinet's foot pedal |
| 5 / 6 | coin, player 1 / 2 |
| 1 / 2 | start, player 1 / 2 |
| F2 / F1 | test / service |
| F11 or Alt+Enter | fullscreen |
| F10 | 60 / 120 fps |

The **Display** menu sets the internal resolution (1x–4x), the aspect ratio (16:9 by default; 4:3 is also available), the frame rate, fullscreen and the light-gun border. The **Controls** menu has Auto Reload, the light-gun switches and the key bindings. The **Arcade** menu inserts coins, presses Test and Service, and switches Sound.

| | Windows | macOS |
| --- | --- | --- |
| Game (imported) | `%LOCALAPPDATA%\VC3\game` | `~/Library/Application Support/vc3/game` |
| Settings | `%LOCALAPPDATA%\VC3\settings` | `~/Library/Application Support/VC3/settings` |
| Log of the last run | `%LOCALAPPDATA%\VC3\vc3.log` | `~/Library/Logs/vc3/vc3.log` |

To import again, delete the `game` folder and start the app.

## Build from source

The repository contains no game code or data. A build lifts the game's own program (`vc3.xbe`, from your copy) to C, then compiles it with the shared Chihiro runtime.

**1. Get the code and tools.** You need git, CMake, Ninja, Python 3 and `glslc` (from the Vulkan SDK, or `brew install shaderc`).

```bash
git clone --recursive https://github.com/lialan/chihiro-recomp.git
cd chihiro-recomp
python3 -m venv .venv && .venv/bin/pip install capstone
```

**2. Point it at the game folder** (the one holding `vc3.xbe` and `media/`). The easiest one is the folder a release imported into (see *Run*), or unpack the `.squashfs` yourself (`unsquashfs -d vc3-game "Virtua Cop 3.squashfs"`).

```bash
export VC3_GAME_DIR="$HOME/Library/Application Support/vc3/game"
```

**3. Analyze and lift** (a few minutes; writes `games/vc3/generated`, which is never committed). `lift.sh` refuses any XBE other than the one this port is made from.

```bash
scripts/analyze.sh vc3
scripts/lift.sh vc3
```

**4. Build a package:**

| Target | Command | Output |
| --- | --- | --- |
| Windows (cross-compiled with MinGW-w64 from macOS or Linux, or in MSYS2 UCRT64) | `scripts/build-windows.sh vc3 --no-lift` | `build-win64/VC3Recomp-v<ver>-Windows.zip` |
| macOS app | `scripts/package-macos.sh vc3 0.2.2` | `build-mac-release/VC3Recomp-v0.2.2-macOS.zip` |
| Steam Frame (in an arm64 Ubuntu 24.04 Docker container; OrbStack runs it natively on Apple Silicon) | `scripts/package-steamframe.sh vc3 0.2.2` | `build-steamframe/VC3Recomp-v0.2.2-SteamFrame.tar.gz` |
| quick native build (macOS, Linux) | `cmake -S . -B build -G Ninja -DCHIHIRO_RENDERER=vulkan -DCHIHIRO_GAMES=vc3 && cmake --build build --target vc3` | `build/vc3`, run as `build/vc3 "$VC3_GAME_DIR"` |

Each script's header lists its dependencies: the Windows build needs a MinGW UCRT prefix with SDL2, zstd, zlib and the Vulkan headers/loader (`WIN64_DEPS`); the macOS package needs SDL2 and Vulkan-Loader built for macOS 13 (`MACOS_DEPS`) and the zstd source (`ZSTD_SRC`). Set `CHIHIRO_VERSION=0.2.2` for the Windows build's version. [`steamframe/README.md`](https://github.com/lialan/chihiro-recomp/blob/vc3-v0.2.2/steamframe/README.md) covers the Steam Frame in more depth.

## Tested on

- **Memory** (v0.2.2): the fix is shared with The House of the Dead III, measured there on Windows 11 with a Radeon 780M (7.6 GB after seven minutes before, about 1.5 GB level after). This release's Windows exe on the same machine: the attract mode for five minutes, about 2 GB, rising only as the texture cache fills. The attract mode renders as before on macOS. The Test button fix is shared code checked in The House of the Dead III only.
- **Auto reload** (v0.2.1), in scripted games on macOS that fire and never reload, aim held on the screen: with it on, the gun refills right after it empties, every time. The switches are checked by a unit test that turns recoil and the MAME outputs off and back on mid-game. The menus build on Windows and macOS but were not clicked through by hand; auto reload has not been tried on a Steam Frame.
- **The hit flash at 16:9** (v0.2.1), in frames dumped from a scripted game: the washed-out picture now covers the whole width, and nothing else in the attract mode or play changes.
- **Light guns**, without physical guns: scripted two-player games register both players' shots, with recoil and rumble at the right moments, on a stand-in serial gun and a MAME-outputs client (macOS); the two-gun reader on Windows 11 with injected input; gun detection and player assignment on Linux with virtual guns. **Not yet tried with a real light gun.** Sinden's recoil through MAME outputs is reported by its users but unconfirmed here; its own recoil-on-trigger works either way.
- **Import:** both accepted files unpack to the same game on Windows 11 (x64) and macOS (Apple Silicon); the Steam Frame import was checked in an arm64 Linux container.
- **Play:** game speed is unchanged from v0.1.1, which ran at 59.8–60 fps on Windows 11 with a Radeon 780M at 1x–2x and 52–60 fps on an Apple M4 Pro. **The Steam Frame package has still not been run on a Frame.**

Built from [`games/vc3`](https://github.com/lialan/chihiro-recomp/tree/vc3-v0.2.2/games/vc3) and [`steamframe/`](https://github.com/lialan/chihiro-recomp/tree/vc3-v0.2.2/steamframe) on the [lialan/xboxrecomp](https://github.com/lialan/xboxrecomp) toolkit. The light-gun code is in [`runtime/src/host`](https://github.com/lialan/chihiro-recomp/tree/vc3-v0.2.2/runtime/src/host) (`lightgun_input.c`, `gun_feedback.c`, `gun_serial.c`, `gun_netout.c`). Third-party licences are in each download's `licenses/`.
