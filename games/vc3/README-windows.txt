Virtua Cop 3 (Sega Chihiro) - native Windows port
==================================================

A static recompilation: the arcade game's code translated to native x64
code, with Vulkan graphics. No emulator.

THE GAME ITSELF IS NOT INCLUDED. You need one file of your own:

    Virtua Cop 3.squashfs     (364,109,824 bytes)
    SHA-256 34bdaf7234f488030584aa4d9f3e3c3241d5aeb17463f3ef090d4a0f40dcec4a

or the arcade disc itself (MAME's GD-ROM image of GDX-0003A; the GDX-0003B
revision is a newer build this port does not run):

    gdx-0003a.chd                    (872,554,878 bytes)
    SHA-256 0d2317a6dc746b20676b345a56181fd19b2f89f829deb1191542d167b815f3eb

Requirements: Windows 10 or 11, 64-bit, and a graphics card with a Vulkan
driver (any recent NVIDIA, AMD or Intel driver has one).

Install and play
----------------
1. VC3Recomp.exe is the whole program: put it anywhere (no installer, no
   other files needed).
2. Run VC3Recomp.exe. If Windows SmartScreen warns about an unrecognised
   app, click "More info", then "Run anyway".
3. It asks for "Virtua Cop 3.squashfs" (or gdx-0003a.chd): choose the
   file (or drag the file onto VC3Recomp.exe). It is checked and unpacked
   once into %LOCALAPPDATA%\VC3\game (about 480 MB); you can delete or
   move the file afterwards. Later starts go straight to the game.

Controls
--------
  Mouse            aim
  Left button      fire
  Right button     reload
  Middle button    the gun's CHANGE button
  Space            the cabinet's foot pedal
  5 / 6            insert coin (player 1 / 2)
  1 / 2            start (player 1 / 2)
  F2 / F1          test / service
  F11 / Alt+Enter  fullscreen
  F10              60 / 120 fps
The window's menus (Display, Controls) set the internal resolution (1x
640x480, 1.5x, 2x, 3x, 4x), the aspect ratio (16:9 by default, 4:3
available), the frame rate, fullscreen and key bindings; the menu bar is
hidden in fullscreen (F11 to leave it). Choices are saved in
%LOCALAPPDATA%\VC3\settings.

Files
-----
  Game (imported):  %LOCALAPPDATA%\VC3\game
  Saves:            %LOCALAPPDATA%\VC3\save
  Settings:         %LOCALAPPDATA%\VC3\settings
  Log (last run):   %LOCALAPPDATA%\VC3\vc3.log
To import again, delete the "game" folder, or drag the .squashfs (or the
.chd) onto VC3Recomp.exe.

Source: https://github.com/lialan/chihiro-recomp  (games/vc3)
Third-party licences (SDL2, zstd, zlib, winpthreads, xboxrecomp, the 3D
gun models) are in licenses/.
