Virtua Cop 3 VR (Sega Chihiro) - native Meta Quest port
=======================================================

A static recompilation: the arcade game's code translated to native arm64
Android code, in VR through OpenXR. No emulator. The game's 3D is around
you in missions, a virtual screen shows movies and menus, and you hold a
handgun.

THE GAME ITSELF IS NOT INCLUDED. You need one file of your own:

    Virtua Cop 3.squashfs     (364,109,824 bytes)
    SHA-256 34bdaf7234f488030584aa4d9f3e3c3241d5aeb17463f3ef090d4a0f40dcec4a

Requirements: Meta Quest 3 or 3S (Quest 2 and Pro also start it), in
developer mode to install apps from outside the Store.

Install and play
----------------
1. Install VirtuaCop3VR.apk: drag it onto SideQuest with the headset
   connected, or run
       adb install -r VirtuaCop3VR.apk
2. Copy "Virtua Cop 3.squashfs" to the headset's Download folder: connect
   the headset to a computer over USB, allow access to its files when the
   headset asks, and copy the file to Quest 3 > Internal shared storage >
   Download (on a Mac, use Android File Transfer or OpenMTP; or
       adb push "Virtua Cop 3.squashfs" /sdcard/Download/ ).
3. Start "Virtua Cop 3 VR" in the headset: App Library, the filter at the
   top right, "Unknown Sources".
4. The first time, it opens the "All files access" setting: allow it for
   Virtua Cop 3 VR, then start the app again. It checks the file and
   unpacks it once into the app's own folder (about 460 MB, a few seconds);
   the game then starts. You can delete the .squashfs from Download
   afterwards. Later starts go straight to the game.
If the file is missing or not the right one, the app says so and closes;
Android/data/org.vc3recomp.vr/files/HOW-TO-ADD-THE-GAME.txt (on the
headset's storage) says why.

Controls
--------
  Trigger                    fire; pulled with the gun off the screen, or
                             the grip squeezed: reload
  A / X on the gun hand      the foot pedal (so is the other hand's grip)
  B / Y on the gun hand      the gun's CHANGE button
  Thumbstick click           Start (with automatic coins, a coin goes in
                             with it)
  Other hand's trigger       move the gun to that hand
  Left menu button (or the   the settings panel: sight, laser, gun model,
  other hand's B / Y, 1 s)   gun hand, stereo 3D, aspect, resolution,
                             screen distance and size, coins, insert coin,
                             recentre, test / service, reset; its Controls
                             row lists every button
  Other hand's thumbstick    move the screen (up/down: nearer/farther,
                             left/right: smaller/larger)
  Other hand's A / X (1 s)   recentre the view
In missions the game's 3D fills your view and the gun shoots well beyond
the game's own screen; movies and menus show on the virtual screen (the
panel's Screen row puts everything there). The panel's choices are saved.

Files (on the headset)
----------------------
  Game (imported):  Android/data/org.vc3recomp.vr/files
  Log (last run):   vc3.log in that folder
  Options:          env.txt in that folder, NAME=value per line
                    (e.g. VC3_FPS_LOG=1)
To import again, uninstall the app (or delete vc3.xbe in that folder) and
start it with the .squashfs in Download. A game folder copied by hand
(vc3.xbe and media/ in /sdcard/VirtuaCop3) works too.

Source: https://github.com/lialan/chihiro-recomp  (games/vc3, quest/)
Third-party licences (SDL2, the OpenXR loader, zstd, xboxrecomp, the 3D
gun models) are in licenses/.
