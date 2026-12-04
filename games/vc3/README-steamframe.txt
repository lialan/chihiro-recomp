Virtua Cop 3 (Sega Chihiro) - native Steam Frame port
=====================================================

A static recompilation: the arcade game's code translated to native AArch64
Linux code, with Vulkan graphics and VR through SteamVR (OpenXR). No
emulator. Two ways to play: launch.sh is VR (the game's 3D around you, a
handgun in your hand), launch-flat.sh the game on Steam's screen.

THE GAME ITSELF IS NOT INCLUDED. You need one file of your own:

    Virtua Cop 3.squashfs     (364,109,824 bytes)
    SHA-256 34bdaf7234f488030584aa4d9f3e3c3241d5aeb17463f3ef090d4a0f40dcec4a

or the arcade disc itself (MAME's GD-ROM image of GDX-0003A; the GDX-0003B
revision is a newer build this port does not run):

    gdx-0003a.chd                    (872,554,878 bytes)
    SHA-256 0d2317a6dc746b20676b345a56181fd19b2f89f829deb1191542d167b815f3eb

Requirements: a Steam Frame (SteamOS) with SteamVR.

Install and play
----------------
1. Copy the VC3Recomp folder to the Frame, e.g. to ~/Games/VC3Recomp
   (in Desktop Mode: unpack VC3Recomp-v0.2.2-SteamFrame.tar.gz there).
2. Put "Virtua Cop 3.squashfs" (or gdx-0003a.chd) in that folder (or in
   ~/Downloads).
3. In Steam, "Add a Non-Steam Game" and choose launch.sh (VR); add
   launch-flat.sh too for the flat game.
4. Start it. The first start checks the file and unpacks it once into
   ~/.local/share/vc3/game; you can delete the file afterwards. Later
   starts go straight to the game. If the file is missing or not the right
   one, it says so (and import.log in the folder says why).

VR controls
-----------
  Trigger                    fire; pulled with the gun off the screen, or
                             the grip squeezed: reload
  A / X on the gun hand      the foot pedal (so is the other hand's grip)
  B / Y on the gun hand      the gun's CHANGE button
  Thumbstick click           Start (a coin goes in with it)
  Other hand's trigger       move the gun to that hand
  Left menu button           the settings panel: sight, laser, gun, stereo,
                             aspect, resolution per eye, screen distance and
                             size, coins, recentre, test / service, reset;
                             its Controls row lists every button
  Other hand's A / X (1 s)   recentre the view

Flat controls (Steam's default gamepad layout)
----------------------------------------------
  Either stick       aim (a red crosshair shows where)
  Right trigger / A  fire
  Left trigger / B   reload
  Bumpers / Y        the foot pedal
  X                  CHANGE
  Start              coin + start;  Back: coin
Mouse and keyboard also work: mouse aims, left fires, right reloads, middle
is CHANGE, Space the pedal, 5 coin, 1 start, F2 test, F10 60 / 120 fps,
F11 fullscreen. The flat game starts in fullscreen (VC3_FULLSCREEN=0: a
window), is 16:9 by default with the HUD at the screen's edges, and marks
each player's aim with a crosshair (VC3_CROSSHAIR=0: none); options go in
env.txt (below).

Light guns (flat game)
----------------------
Any light gun that works as a mouse aims and fires; pull the trigger off
the screen (or press its right button) to reload. Two guns play two
players, each read on its own through /dev/input (the user must be in the
"input" group): a gun is the player it names (OpenFIRE, GUN4IR, Blamcon),
else the next free player when its trigger is first pulled.

Recoil and rumble follow the game itself (a shot fired, a hit taken):
GUN4IR, OpenFIRE, Retro Shooter RS3 Reaper and Blamcon guns are found by
USB; anything else through MAME network outputs on 127.0.0.1:8000 (game
name vcop3; P1_CtmRecoil, P1_Damaged, ... -- QMamehook reads them).
Options in env.txt: VC3_GUN1_PORT=/dev/ttyACM0 (or off),
VC3_GUN2_PORT, VC3_RECOIL=0, VC3_GUN_NETOUT=0,
VC3_LIGHTGUNS=0, VC3_GUN_BORDER=2 (the white border Sinden guns
need, 2% of the height), VC3_AUTO_RELOAD=1 (an empty gun reloads
itself).

Files
-----
  Game (imported):  ~/.local/share/vc3/game
  Saves:            save/ in the folder
  Settings:         config/ in the folder
  Log (last run):   vc3.log in the folder (import.log for the import)
  Options:          env.txt in the folder, NAME=value per line
                    (e.g. VC3_SCALE=2, VC3_ASPECT=4:3, VC3_FPS=120)
To import again, delete ~/.local/share/vc3/game. game-dir.txt in the folder
can name another game folder (vc3.xbe + media/) instead.

The first start of each scene compiles its shaders once; later starts reuse
them.

Source: https://github.com/lialan/chihiro-recomp  (games/vc3, steamframe/)
Third-party licences (OpenXR loader, zstd, xboxrecomp, the 3D gun models)
are in licenses/. SDL2 and the Vulkan loader are SteamOS's own.
