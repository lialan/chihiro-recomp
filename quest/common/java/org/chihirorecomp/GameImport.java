// A Chihiro game's files for the Quest app: whether a folder holds the game,
// and the first-launch import of the one file the player has (game.conf's
// SOURCE_FILE, the Batocera SquashFS image) into the app's own folder, as
// the desktop releases do: its SHA-256 is checked, it is unpacked into a
// temporary folder (runtime/src/xr/android_import.c, in libmain.so), the
// XBE's SHA-256 is checked, and its contents are moved into place, the XBE
// last. Plain Java (no Android), so tests/quest_import_test.sh runs it on a
// desktop JVM.
package org.chihirorecomp;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.security.MessageDigest;

public final class GameImport {
    public final String xbe, xbeSha256, dataDir, sourceFile, sourceSha256;

    public GameImport(String xbe, String xbeSha256, String dataDir, String sourceFile, String sourceSha256) {
        this.xbe = xbe;
        this.xbeSha256 = xbeSha256;
        this.dataDir = dataDir;
        this.sourceFile = sourceFile;
        this.sourceSha256 = sourceSha256;
    }

    /* null when done, else why not; image unpacked into folder, a new one */
    static native String nativeUnpack(String image, String folder);

    public boolean hasGame(File dir) {
        return dir != null && new File(dir, xbe).canRead() && new File(dir, dataDir).isDirectory();
    }

    /* The first folder holding SOURCE_FILE, or null. */
    public File findSource(File... dirs) {
        for (File d : dirs) {
            File f = d == null ? null : new File(d, sourceFile);
            if (f != null && f.isFile() && f.canRead())
                return f;
        }
        return null;
    }

    /* The game from source into dir (beside what is there already): null
     * when done, else what went wrong, for the player. */
    public String importInto(File source, File dir) {
        File tmp = new File(dir, ".import");
        try {
            if (!sourceSha256.equalsIgnoreCase(sha256(source)))
                return source + " is not the \"" + sourceFile + "\" this app is made for (SHA-256 "
                    + sourceSha256 + ").";
            deleteTree(tmp);
            String err = nativeUnpack(source.getPath(), tmp.getPath());
            if (err != null)
                return "Could not unpack " + source + ": " + err;
            File x = new File(tmp, xbe);
            if (!x.isFile() || !xbeSha256.equalsIgnoreCase(sha256(x)))
                return source + " does not hold the " + xbe + " this app is made for.";
            File[] entries = tmp.listFiles();
            if (entries == null)
                return "Could not read " + tmp;
            for (File e : entries)
                if (!e.getName().equals(xbe))
                    moveInto(e, dir);
            moveInto(x, dir);
            return null;
        } catch (IOException e) {
            return "Could not import " + source + ": " + e.getMessage();
        } finally {
            deleteTree(tmp);
        }
    }

    private static void moveInto(File f, File dir) throws IOException {
        File to = new File(dir, f.getName());
        deleteTree(to);                 /* a partial earlier import */
        if (!f.renameTo(to))
            throw new IOException("cannot move " + f + " to " + to);
    }

    static void deleteTree(File f) {
        File[] in = f.isDirectory() && !Files.isSymbolicLink(f.toPath()) ? f.listFiles() : null;
        if (in != null)
            for (File c : in)
                deleteTree(c);
        f.delete();
    }

    static String sha256(File f) throws IOException {
        MessageDigest md;
        try {
            md = MessageDigest.getInstance("SHA-256");
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IOException(e.toString());
        }
        byte[] buf = new byte[1 << 20];
        try (InputStream in = new FileInputStream(f)) {
            for (int n; (n = in.read(buf)) > 0; )
                md.update(buf, 0, n);
        }
        StringBuilder hex = new StringBuilder();
        for (byte b : md.digest())
            hex.append(String.format("%02x", b));
        return hex.toString();
    }
}
