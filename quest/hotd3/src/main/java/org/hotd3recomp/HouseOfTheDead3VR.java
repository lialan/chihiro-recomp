// House of the Dead III VR for Meta Quest: the shared Chihiro activity
// (quest/common/java) with this game's game.conf (BuildConfig). It finds the
// game (hod3xb.xbe, FS/ and MVI/) in the app's own folder or
// /sdcard/HouseOfTheDead3, or imports "House Of the Dead 3.squashfs" (or the
// arcade disc, gdx-0001.chd) from the headset's Download folder on a first
// start.
package org.hotd3recomp;

import org.chihirorecomp.ChihiroActivity;
import org.chihirorecomp.GameImport;

public class HouseOfTheDead3VR extends ChihiroActivity {
    public HouseOfTheDead3VR() {
        super(BuildConfig.GAME_APP, BuildConfig.GAME_HEADSET_DIR,
              new GameImport(BuildConfig.GAME_XBE, BuildConfig.GAME_XBE_SHA256, BuildConfig.GAME_DATA_DIR,
                             BuildConfig.GAME_SOURCE_FILE, BuildConfig.GAME_SOURCE_SHA256,
                             BuildConfig.GAME_DISC_FILE, BuildConfig.GAME_DISC_SHA256));
    }
}
