#!/usr/bin/env bash
# The Quest app's first-launch import, off the headset: the same Java
# (quest/common/java/org/chihirorecomp/GameImport.java) and C
# (runtime/src/xr/android_import.c, squashfs_import.c / squashfs_unpack.c /
# chd_import.c, zstd's decoder from the release quest/build.sh fetches, the
# LZMA decoder in third_party/lzma, zlib) on this machine's JVM. Imports the
# player's SquashFS (or the game's arcade disc, its DISC_FILE) into a scratch
# folder, compares it with an unpacked reference folder, and checks that a
# wrong file is refused.
#
#   tests/quest_import_test.sh <id> <image.squashfs | disc.chd> <reference folder>
#
# e.g. tests/quest_import_test.sh hotd3 "$HOME/Downloads/VR/HOTD3/rom/House Of the Dead 3.squashfs" \
#          "$HOME/Downloads/VR/HOTD3/extracted"
#      tests/quest_import_test.sh hotd3 "$HOME/Downloads/gdx-0001.chd" "$HOME/Downloads/VR/HOTD3/extracted"
# Needs a JDK 17+ (JAVA_HOME, else Homebrew's openjdk@21) and a C compiler.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ID="${1:?usage: $0 <id> <image> <reference folder>}"; IMAGE="${2:?}"; REF="${3:?}"
. "$ROOT/games/$ID/game.conf"
ZSTD_SRC="${ZSTD_SRC:-${DEPS:-$HOME/Downloads/VR/deps}/zstd-1.5.7}"
[ -f "$ZSTD_SRC/lib/decompress/zstd_decompress.c" ] || { echo "no zstd sources in $ZSTD_SRC (quest/build.sh fetches them)"; exit 1; }
[ -n "${JAVA_HOME:-}" ] || JAVA_HOME=/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT

case "$(uname -s)" in Darwin) LIB=libchihiroimport.dylib; OS=darwin ;; *) LIB=libchihiroimport.so; OS=linux ;; esac
cc -O2 -shared -fPIC -DZSTD_DISABLE_ASM=1 -DSQUASHFS_UNPACK_NO_MAIN=1 \
    -I"$JAVA_HOME/include" -I"$JAVA_HOME/include/$OS" -I"$ROOT/runtime/src/host" -I"$ZSTD_SRC/lib" \
    -I"$ROOT/third_party/lzma" \
    -o "$T/$LIB" "$ROOT/runtime/src/xr/android_import.c" \
    "$ROOT/runtime/src/host/squashfs_unpack.c" "$ROOT/runtime/src/host/squashfs_import.c" \
    "$ROOT/runtime/src/host/chd_import.c" "$ROOT/third_party/lzma/LzmaDec.c" \
    "$ZSTD_SRC"/lib/common/*.c "$ZSTD_SRC"/lib/decompress/*.c -lz

mkdir -p "$T/src/org/chihirorecomp" "$T/classes"
cp "$ROOT/quest/common/java/org/chihirorecomp/GameImport.java" "$T/src/org/chihirorecomp/"
cat > "$T/src/org/chihirorecomp/ImportTest.java" <<'EOF'
package org.chihirorecomp;

import java.io.File;
import java.io.FileOutputStream;

public class ImportTest {
    static void check(boolean ok, String what) {
        if (!ok) { System.err.println("FAIL: " + what); System.exit(1); }
        System.out.println("ok: " + what);
    }

    public static void main(String[] a) throws Exception {
        System.load(a[0]);
        GameImport g = new GameImport(a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
        File image = new File(a[8]), own = new File(a[9]), junk = new File(a[10]);

        /* what the app's folder may hold already: a setting, a partial import */
        own.mkdirs();
        try (FileOutputStream o = new FileOutputStream(new File(own, "env.txt"))) { o.write("X=1\n".getBytes()); }
        new File(own, g.dataDir).mkdirs();
        new FileOutputStream(new File(new File(own, g.dataDir), "stale.bin")).close();
        check(!g.hasGame(own), "no game before the import");

        /* a wrong file under the right name is refused, nothing left behind */
        junk.mkdirs();
        try (FileOutputStream o = new FileOutputStream(new File(junk, g.sourceFile))) { o.write(new byte[4096]); }
        File wrong = g.findSource(new File("/nonexistent"), junk);
        check(wrong != null, "findSource finds the file");
        String r = g.importInto(wrong, own);
        System.out.println("  refused: " + r);
        check(r != null && r.contains("is not"), "a file with the wrong SHA-256 is refused");
        check(!new File(own, ".import").exists(), "no temporary folder left");

        long t0 = System.nanoTime();
        r = g.importInto(image, own);
        check(r == null, "import: " + r);
        System.out.println("  " + (System.nanoTime() - t0) / 1000000 + " ms");
        check(g.hasGame(own), "the game is there after the import");
        check(new File(own, "env.txt").isFile(), "existing files kept");
        check(!new File(new File(own, g.dataDir), "stale.bin").exists(), "a partial earlier import replaced");
        check(!new File(own, ".import").exists(), "no temporary folder left");
    }
}
EOF
"$JAVA_HOME/bin/javac" -d "$T/classes" "$T/src/org/chihirorecomp/"*.java
"$JAVA_HOME/bin/java" -cp "$T/classes" org.chihirorecomp.ImportTest "$T/$LIB" \
    "$XBE" "$XBE_SHA256" "$DATA_DIR" "$SOURCE_FILE" "$SOURCE_SHA256" "${DISC_FILE:-}" "${DISC_SHA256:-}" \
    "$IMAGE" "$T/own" "$T/junk"
rm "$T/own/env.txt"
diff -r "$REF" "$T/own" && echo "ok: identical to $REF"
