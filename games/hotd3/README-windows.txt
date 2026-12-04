The House of the Dead III (Sega Chihiro) - native Windows port
===============================================================

A static recompilation: the arcade game's code translated to native x64
code, with Vulkan graphics. No emulator.

THE GAME ITSELF IS NOT INCLUDED. You need one file of your own:

    House Of the Dead 3.squashfs     (331,288,576 bytes)
    SHA-256 5b24985d649b4ccf9e486d8de12bf4b6508fe88740c64c9bf472bed0667308c3

or the arcade disc itself (MAME's GD-ROM image of GDX-0001):

    gdx-0001.chd                     (371,014,009 bytes)
    SHA-256 8567fac3c6e24ba56a201d6cbb3c410f70d4b08a2aa69b98bf59a0845ba0bd48

Requirements: Windows 10 or 11, 64-bit, and a graphics card with a Vulkan
driver (any recent NVIDIA, AMD or Intel driver has one).

Install and play
----------------
1. HOTD3Recomp.exe is the whole program: put it anywhere (no installer, no
   other files needed).
2. Run HOTD3Recomp.exe. If Windows SmartScreen warns about an unrecognised
   app, click "More info", then "Run anyway".
3. It asks for "House Of the Dead 3.squashfs" (or gdx-0001.chd): choose the
   file (or drag the file onto HOTD3Recomp.exe). It is checked and unpacked
   once into %LOCALAPPDATA%\HOTD3\game (about 360 MB); you can delete or
   move the file afterwards. Later starts go straight to the game.

Controls
--------
  Mouse            aim
  Left button      fire
  Right button     reload
  5 / 6            insert coin (player 1 / 2)
  1 / 2            start (player 1 / 2)
  F2 / F1          test / service
  F11 / Alt+Enter  fullscreen (the game starts in it)
  F10              60 / 120 fps
The window's menus set:
  Display   the internal resolution (1x 640x480, 1.5x, 2x, 3x, 4x), the
            aspect ratio (16:9 by default, 4:3 available), the frame rate,
            fullscreen and the light gun border
  Controls  Auto Reload (an empty gun reloads itself; off by default),
            Light Guns, Recoil and Rumble, MAME Outputs, Hide Mouse
            Cursor, Crosshair (each player's aim marked: red player 1,
            blue player 2; on by default), and key bindings
  Arcade    Insert Coin (player 1 / 2), the Test button (the game's
            operator menu: difficulty, lives, free play), the Service
            button, and Sound (from the next start)
The menu bar is
hidden in fullscreen (F11 to leave it). Choices are saved in
%LOCALAPPDATA%\HOTD3\settings.

Light guns
----------
Any light gun that works as a mouse aims and fires; pull the trigger with
the gun pointed off the screen (or press its right button) to reload. Two
guns play two players: each gun is read on its own and is the player it
names itself (OpenFIRE, GUN4IR and Blamcon guns say P1/P2), else the next
free player when its trigger is first pulled. An ordinary mouse is never
taken for a gun.

Recoil and rumble follow the game itself -- a shot fired, a hit taken --
not every trigger pull:
  GUN4IR, OpenFIRE, Retro Shooter RS3 Reaper, Blamcon
                   found by USB on their own; or name each gun's COM port
                   (see the settings below)
  Sinden (its software set to take recoil from MAME outputs), and any
                   gun MAMEHooker, OutputHooker or QMamehook drives:
                   through MAME network outputs on 127.0.0.1:8000: game
                   name hotd3, outputs P1_CtmRecoil / P2_CtmRecoil (a
                   shot), P1_Damaged / P2_Damaged (a hit), P1_Ammo,
                   P1_Life, P1_LmpStart and the like
Sinden guns find the screen by a white border: Display > Light Gun Border
draws one around the picture (play in fullscreen).

Settings (one name=value a line in %LOCALAPPDATA%\HOTD3\settings):
  gun1_port=COM5    player 1's gun on COM5 (gun2_port: player 2's);
                    blamcon:COM7 for a Blamcon; auto (the default) finds
                    them; off: none
  recoil=0          nothing to the serial guns
  gun_netout=0      no network outputs (gun_netout_port=8001: another port)
  lightguns=0       guns read as the mouse only (player 1)
  gun_border=2      the Sinden border, 2% of the height (0: none)
  auto_reload=1     an empty gun reloads itself (Controls > Auto Reload)
  hide_cursor=1     no mouse cursor over the game (Controls > Hide Mouse
                    Cursor); the Crosshair hides it too
  crosshair=0       no crosshair (Controls > Crosshair)
  fullscreen=0      start in a window (Display > Fullscreen saves the
                    choice)
  sound=0           no sound, from the next start (Arcade > Sound)
The crosshair can be a picture of your own: put a PNG (up to 512x512,
drawn at its own size on a 480-line picture) at
%LOCALAPPDATA%\HOTD3\crosshair.png.

Files
-----
  Game (imported):  %LOCALAPPDATA%\HOTD3\game
  Saves:            %LOCALAPPDATA%\HOTD3\save
  Settings:         %LOCALAPPDATA%\HOTD3\settings
  Log (last run):   %LOCALAPPDATA%\HOTD3\hotd3.log
To import again, delete the "game" folder, or drag the .squashfs (or the
.chd) onto HOTD3Recomp.exe.

Source: https://github.com/lialan/chihiro-recomp  (games/hotd3)
Third-party licences (SDL2, zstd, zlib, winpthreads, xboxrecomp, the 3D
gun models) are in licenses/.
