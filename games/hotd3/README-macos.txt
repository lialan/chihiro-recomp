The House of the Dead III (Sega Chihiro) - native macOS port
=============================================================

A static recompilation: the arcade game's code translated to native Apple
Silicon code, with Vulkan graphics (MoltenVK). No emulator.

THE GAME ITSELF IS NOT INCLUDED. You need one file of your own:

    House Of the Dead 3.squashfs     (331,288,576 bytes)
    SHA-256 5b24985d649b4ccf9e486d8de12bf4b6508fe88740c64c9bf472bed0667308c3

or the arcade disc itself (MAME's GD-ROM image of GDX-0001):

    gdx-0001.chd                     (371,014,009 bytes)
    SHA-256 8567fac3c6e24ba56a201d6cbb3c410f70d4b08a2aa69b98bf59a0845ba0bd48

Requirements: a Mac with Apple Silicon (M1 or later), macOS 13 or later.

Install and play
----------------
1. Move HOTD3Recomp.app to Applications (or anywhere).
2. Open it. The app is not notarized, so the first time macOS refuses:
   open System Settings > Privacy & Security, scroll down and click
   "Open Anyway" next to HOTD3Recomp, then open it again.
   (Or in Terminal: xattr -dr com.apple.quarantine /Applications/HOTD3Recomp.app)
3. It asks for "House Of the Dead 3.squashfs" (or gdx-0001.chd): choose the
   file. It is checked and unpacked once (a few seconds) into
   ~/Library/Application Support/hotd3/game; you can delete or move the
   file afterwards. Later launches go straight to the game.

Controls
--------
  Mouse            aim
  Left button      fire
  Right button     reload
  5 / 6            insert coin (player 1 / 2)
  1 / 2            start (player 1 / 2)
  F2 / F1          test / service
  F11 / Alt+Enter  fullscreen (the game starts in it)
The menus set:
  Display   the aspect ratio (16:9 by default, 4:3 available), internal
            resolution (1x 640x480, 1.5x, 2x, 3x, 4x), frame rate and the
            light gun border
  Controls  Auto Reload (an empty gun reloads itself; off by default),
            Recoil and Rumble, MAME Outputs, Hide Mouse Cursor, Crosshair
            (each player's aim marked: red player 1, blue player 2; on by
            default), and key bindings
  Arcade    Insert Coin (player 1 / 2), the Test button (the game's
            operator menu: difficulty, lives, free play), the Service
            button, and Sound (from the next start)
Choices are saved in ~/Library/Application Support/HOTD3/settings.
The game starts in fullscreen; fullscreen=0 in that file starts it in a
window. crosshair=0 turns the crosshair off.
The crosshair can be a picture of your own: put a PNG (up to 512x512,
drawn at its own size on a 480-line picture) at
~/Library/Application Support/HOTD3/crosshair.png.

Light guns
----------
A light gun that works as a mouse aims and fires for player 1 (two guns
read apart are for Windows and Linux). Recoil works here too: name the
gun's serial port in the settings file (gun1_port=/dev/cu.usbmodem...), or
use MAME network outputs on 127.0.0.1:8000.

Files
-----
  Game (imported):  ~/Library/Application Support/hotd3/game
  Saves:            ~/Library/Application Support/hotd3-recomp
  Log (last run):   ~/Library/Logs/hotd3/hotd3.log
To import again, delete the "game" folder and reopen the app.

Source: https://github.com/lialan/chihiro-recomp  (games/hotd3)
Third-party licences are in licenses/.
