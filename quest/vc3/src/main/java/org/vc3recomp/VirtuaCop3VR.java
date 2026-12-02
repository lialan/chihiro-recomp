// Virtua Cop 3 VR for Meta Quest: the shared Chihiro activity
// (quest/common/java) with this game's game.conf (BuildConfig). It finds the
// game (vc3.xbe and media/) in the app's own folder or /sdcard/VirtuaCop3,
// or imports "Virtua Cop 3.squashfs" (or the arcade disc, gdx-0003a.chd)
// from the headset's Download folder on a first start.
package org.vc3recomp;

import org.chihirorecomp.ChihiroActivity;
import org.chihirorecomp.GameImport;

public class VirtuaCop3VR extends ChihiroActivity {
    public VirtuaCop3VR() {
        super(BuildConfig.GAME_APP, BuildConfig.GAME_HEADSET_DIR,
              new GameImport(BuildConfig.GAME_XBE, BuildConfig.GAME_XBE_SHA256, BuildConfig.GAME_DATA_DIR,
                             BuildConfig.GAME_SOURCE_FILE, BuildConfig.GAME_SOURCE_SHA256,
                             BuildConfig.GAME_DISC_FILE, BuildConfig.GAME_DISC_SHA256));
    }
}
