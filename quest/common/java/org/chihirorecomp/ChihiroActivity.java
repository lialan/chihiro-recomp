// A Chihiro game's Quest activity, every game's (quest/<id> subclasses it
// with its game.conf, chihiro-app.gradle's BuildConfig). All of the game
// runs natively (libmain.so, runtime/src/xr/); this finds the player's game,
// imports it on a first start, and loads the libraries.
//
// The game (its XBE and data folder) is looked for as
// runtime/src/xr/android_main.c does:
//   /sdcard/Android/data/<package>/files   (the app's own folder)
//   HEADSET_DIR, e.g. /sdcard/VirtuaCop3    (a folder copied by hand,
//                                            quest/install.sh)
// Without it, the one file the player has (SOURCE_FILE) is looked for in
// the app's own folder, then, with all-files access (asked for), in
// /sdcard/Download, HEADSET_DIR and /sdcard, and imported into the app's
// own folder (GameImport) on a thread of its own; SDL_main waits for it
// (getArguments runs on SDL's main thread just before it). Without either,
// the app says what to do, writes it to HOW-TO-ADD-THE-GAME.txt in its own
// folder, and closes.
package org.chihirorecomp;

import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.util.Log;
import android.widget.Toast;
import java.io.File;
import java.io.FileOutputStream;
import org.libsdl.app.SDLActivity;

public abstract class ChihiroActivity extends SDLActivity {
    private static final String TAG = "ChihiroActivity";
    private final String app, headsetDir;
    private final GameImport game;
    private String problem;             /* null: the game is there, or being imported */
    private File importFrom;
    /* one import per process, whichever activity instance started it */
    private static Thread importer;
    private static volatile String importProblem;

    protected ChihiroActivity(String app, String headsetDir, GameImport game) {
        this.app = app;
        this.headsetDir = headsetDir;
        this.game = game;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        problem = checkGame();
        super.onCreate(savedInstanceState);
        if (problem != null) {
            Toast.makeText(this, problem, Toast.LENGTH_LONG).show();
            finish();
        } else if (importFrom != null && importer == null) {
            final File own = getExternalFilesDir(null), from = importFrom;
            String msg = "Importing " + from + " (only this once)...";
            Log.i(TAG, msg);
            Toast.makeText(this, msg, Toast.LENGTH_LONG).show();
            importer = new Thread(() -> {
                long t0 = System.nanoTime();
                importProblem = game.importInto(from, own);
                if (importProblem == null) {
                    Log.i(TAG, "imported " + from + " in " + (System.nanoTime() - t0) / 1000000
                          + " ms; it is no longer needed");
                    writeHelp(own, null);
                } else {
                    Log.e(TAG, importProblem);
                    writeHelp(own, importProblem);
                }
            }, "GameImport");
            importer.start();
        }
    }

    @Override
    public void loadLibraries() {
        if (problem != null) throw new RuntimeException(problem);   /* SDL then starts nothing */
        super.loadLibraries();
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "openxr_loader", "main" };
    }

    /* SDL's main thread, before SDL_main: the game must be in place. On a
     * failed import SDL_main finds no game and the activity closes. */
    @Override
    protected String[] getArguments() {
        if (importer != null) {
            try {
                importer.join();
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
            final String p = importProblem;
            if (p != null)
                runOnUiThread(() -> Toast.makeText(this, p, Toast.LENGTH_LONG).show());
        }
        return super.getArguments();
    }

    private String checkGame() {
        File own = getExternalFilesDir(null);
        File shared = new File(headsetDir);
        File sdcard = Environment.getExternalStorageDirectory();
        File download = new File(sdcard, Environment.DIRECTORY_DOWNLOADS);
        for (File base : new File[] { own, shared })
            if (game.hasGame(base)) {
                writeHelp(own, null);
                return null;
            }
        /* the app's own folder needs no permission */
        importFrom = game.findSource(own);
        String msg;
        if (importFrom != null)
            return null;
        if (!Environment.isExternalStorageManager()) {
            msg = "Allow " + app + " to access all files (to read your " + game.wanted()
                + " in the headset's Download folder), then start it again.";
            askForFileAccess();
        } else {
            importFrom = game.findSource(download, shared, sdcard);
            if (importFrom != null)
                return null;
            msg = "Copy your " + game.wanted()
                + " into the headset's Download folder, then start " + app + " again.";
        }
        writeHelp(own, msg);
        Log.e(TAG, msg);
        return msg;
    }

    /* Called from the game (main.c's relaunch, through quest_host.c):
     * leaving the test menu reboots the cabinet. Restart starts the game
     * again once this process is gone. */
    public void restartGame() {
        Log.i(TAG, "restarting the game");
        Intent again = new Intent(this, Restart.class);
        again.putExtra(Restart.PID, android.os.Process.myPid());
        again.putExtra(Restart.ACTIVITY, getClass().getName());
        again.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        startActivity(again);
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    private void askForFileAccess() {
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                                     Uri.parse("package:" + getPackageName())));
        } catch (Exception e) {
            Log.w(TAG, "no all-files access screen: " + e);
        }
    }

    private void writeHelp(File own, String msg) {
        if (own == null) return;
        File help = new File(own, "HOW-TO-ADD-THE-GAME.txt");
        if (msg == null) { help.delete(); return; }
        String text =
            app + " needs your own copy of the arcade game (Sega Chihiro), one file:\n\n" +
            "    " + game.sourceFile + "\n" +
            "    SHA-256 " + game.sourceSha256 + "\n\n" +
            (game.discFile.isEmpty() ? "" :
                "or the arcade disc:\n\n" +
                "    " + game.discFile + "\n" +
                "    SHA-256 " + game.discSha256 + "\n\n") +
            "Last start: " + msg + "\n\n" +
            "Copy it into the headset's Download folder: connect the headset to a\n" +
            "computer over USB, allow access to its files in the headset, and copy the\n" +
            "file to Internal shared storage > Download. Start the app and allow it to\n" +
            "access all files when it asks; on the next start it checks the file and\n" +
            "unpacks it into this folder, once. The file can be deleted afterwards.\n\n" +
            "(A game folder copied by hand works too: " + game.xbe + " and its " + game.dataDir + "\n" +
            "folder in " + headsetDir + ".)\n";
        try (FileOutputStream out = new FileOutputStream(help)) {
            out.write(text.getBytes("UTF-8"));
        } catch (Exception e) {
            Log.w(TAG, "cannot write " + help + ": " + e);
        }
    }
}
