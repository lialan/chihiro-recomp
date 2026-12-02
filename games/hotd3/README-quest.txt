The House of the Dead III VR (Sega Chihiro) - native Meta Quest port
====================================================================

A static recompilation: the arcade game's code translated to native arm64
Android code, in VR through OpenXR. No emulator. The game's world is all
around you, a virtual screen shows movies and menus, and you hold the
cabinet's pump-action shotgun.

THE GAME ITSELF IS NOT INCLUDED. You need one file of your own:

    House Of the Dead 3.squashfs     (331,288,576 bytes)
    SHA-256 5b24985d649b4ccf9e486d8de12bf4b6508fe88740c64c9bf472bed0667308c3

or the arcade disc itself (MAME's GD-ROM image of GDX-0001):

    gdx-0001.chd                     (371,014,009 bytes)
    SHA-256 8567fac3c6e24ba56a201d6cbb3c410f70d4b08a2aa69b98bf59a0845ba0bd48

Requirements: Meta Quest 3 or 3S (Quest 2 and Pro also start it), in
developer mode to install apps from outside the Store.

Install and play
----------------
1. Install HouseOfTheDead3VR.apk: drag it onto SideQuest with the headset
   connected, or run
       adb install -r HouseOfTheDead3VR.apk
2. Copy "House Of the Dead 3.squashfs" (or gdx-0001.chd) to the headset's
   Download folder:
   connect the headset to a computer over USB, allow access to its files
   when the headset asks, and copy the file to Quest 3 > Internal shared
   storage > Download (on a Mac, use Android File Transfer or OpenMTP; or
       adb push "House Of the Dead 3.squashfs" /sdcard/Download/ ).
3. Start "House of the Dead III VR" in the headset: App Library, the filter
   at the top right, "Unknown Sources".
4. The first time, it opens the "All files access" setting: allow it for
   House of the Dead III VR, then start the app again. It checks the file
   and unpacks it once into the app's own folder (about 360 MB, a few
   seconds); the game then starts. You can delete the file from Download
   afterwards. Later starts go straight to the game.
If the file is missing or not the right one, the app says so and closes;
Android/data/org.hotd3recomp.vr/files/HOW-TO-ADD-THE-GAME.txt (on the
headset's storage) says why.

Controls
--------
  Trigger                    fire; pulled with the gun off the screen, or
                             the grip squeezed: reload
  Thumbstick click           Start (with automatic coins, a coin goes in
                             with it)
  Other hand's trigger       move the gun to that hand
  Left menu button (or the   the settings panel: sight, laser, gun hand,
  other hand's B / Y, 1 s)   stereo 3D, aspect, resolution, screen distance
                             and size, coins, insert coin, recentre,
                             test / service, reset; its Controls row lists
                             every button
  Other hand's thumbstick    move the screen (up/down: nearer/farther,
                             left/right: smaller/larger)
  Other hand's A / X (1 s)   recentre the view
The shotgun aims where its laser meets the world; turn round and the stage
is there too. The panel's choices are saved.

Known issues in this version: the Quest 3's GPU holds 37-60 fps in heavy
scenes (not yet a steady 60), and the game has been seen to freeze now and
then (restart the app).

Files (on the headset)
----------------------
  Game (imported):  Android/data/org.hotd3recomp.vr/files
  Log (last run):   hotd3.log in that folder
  Options:          env.txt in that folder, NAME=value per line
                    (e.g. HOTD3_SOUND=0)
To import again, uninstall the app (or delete hod3xb.xbe in that folder)
and start it with the .squashfs (or the .chd) in Download. A game folder copied by hand
(hod3xb.xbe, FS/ and MVI/ in /sdcard/HouseOfTheDead3) works too.

Source: https://github.com/lialan/chihiro-recomp  (games/hotd3, quest/)
Third-party licences (SDL2, the OpenXR loader, zstd, xboxrecomp, the 3D
gun models) are in licenses/.
