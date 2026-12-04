Virtua Cop 3 (Sega Chihiro) - native macOS port
===============================================

A static recompilation: the arcade game's code translated to native Apple
Silicon code, with Vulkan graphics (MoltenVK). No emulator.

THE GAME ITSELF IS NOT INCLUDED. You need one file of your own:

    Virtua Cop 3.squashfs     (364,109,824 bytes)
    SHA-256 34bdaf7234f488030584aa4d9f3e3c3241d5aeb17463f3ef090d4a0f40dcec4a

or the arcade disc itself (MAME's GD-ROM image of GDX-0003A; the GDX-0003B
revision is a newer build this port does not run):

    gdx-0003a.chd                    (872,554,878 bytes)
    SHA-256 0d2317a6dc746b20676b345a56181fd19b2f89f829deb1191542d167b815f3eb

Requirements: a Mac with Apple Silicon (M1 or later), macOS 13 or later.

Install and play
----------------
1. Move VC3Recomp.app to Applications (or anywhere).
2. Open it. The app is not notarized, so the first time macOS refuses:
   open System Settings > Privacy & Security, scroll down and click
   "Open Anyway" next to VC3Recomp, then open it again.
   (Or in Terminal: xattr -dr com.apple.quarantine /Applications/VC3Recomp.app)
3. It asks for "Virtua Cop 3.squashfs" (or gdx-0003a.chd): choose the
   file. It is checked and unpacked once (a few seconds) into
   ~/Library/Application Support/vc3/game; you can delete or move the
   file afterwards. Later launches go straight to the game.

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
The menus set:
  Display   the aspect ratio (16:9 by default, 4:3 available), internal
            resolution (1x 640x480, 1.5x, 2x, 3x, 4x), frame rate and the
            light gun border
  Controls  Auto Reload (an empty gun reloads itself; off by default),
            Recoil and Rumble, MAME Outputs, Hide Mouse Cursor, and key
            bindings
  Arcade    Insert Coin (player 1 / 2), the Test button (the game's
            operator menu: difficulty, lives, free play), the Service
            button, and Sound (from the next start)
Choices are saved in
~/Library/Application Support/VC3/settings.
The game starts in fullscreen; fullscreen=0 in that file starts it in a
window. crosshair=0 turns the crosshair off.
The crosshair can be a picture of your own: put a PNG (up to 512x512,
drawn at its own size on a 480-line picture) at
~/Library/Application Support/VC3/crosshair.png.

Light guns
----------
A light gun that works as a mouse aims and fires for player 1 (two guns
read apart are for Windows and Linux). Recoil works here too: name the
gun's serial port in the settings file (gun1_port=/dev/cu.usbmodem...), or
use MAME network outputs on 127.0.0.1:8000.

Files
-----
  Game (imported):  ~/Library/Application Support/vc3/game
  Saves:            ~/Library/Application Support/vc3-recomp
  Log (last run):   ~/Library/Logs/vc3/vc3.log
To import again, delete the "game" folder and reopen the app.

Source: https://github.com/lialan/chihiro-recomp  (games/vc3)
Third-party licences are in licenses/.
