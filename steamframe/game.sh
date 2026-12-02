# Sourced by launch.sh and launch-flat.sh: sets GAME_DIR to the game's
# folder (vc3.xbe + media/), importing it on a first start from the one
# file the player has, or stops with a message.
#
#   1. game-dir.txt beside the launchers names a folder: that one.
#   2. ~/.local/share/vc3/game, imported before.
#   3. ~/work/vc3-game (a folder copied by hand, as before).
#   4. Otherwise import "Virtua Cop 3.squashfs" (or the arcade disc,
#      gdx-0003a.chd): the path given as the launcher's first argument or in
#      VC3_SOURCE, else the file beside the launchers or in ~/Downloads. Its
#      SHA-256 is checked, it is unpacked (squashfs-unpack, beside the
#      launchers, reads both) into a temporary folder, and vc3.xbe's SHA-256
#      is checked before it becomes the game folder.
SOURCE_FILE="Virtua Cop 3.squashfs"
SOURCE_SHA256=34bdaf7234f488030584aa4d9f3e3c3241d5aeb17463f3ef090d4a0f40dcec4a
DISC_FILE="gdx-0003a.chd"
DISC_SHA256=0d2317a6dc746b20676b345a56181fd19b2f89f829deb1191542d167b815f3eb
XBE_SHA256=85fcc40d1653609d905906f15beb507057089d2be61eadc36fe369827580a7c8
DATA="${XDG_DATA_HOME:-$HOME/.local/share}/vc3"

say() {   # the terminal, the log, and a dialog when there is a screen
    echo "$*" >&2
    if command -v zenity >/dev/null 2>&1; then
        zenity --error --title "Virtua Cop 3" --text "$*" >/dev/null 2>&1
    elif command -v kdialog >/dev/null 2>&1; then
        kdialog --title "Virtua Cop 3" --error "$*" >/dev/null 2>&1
    fi
}
sha() { sha256sum "$1" 2>/dev/null | cut -d' ' -f1; }

GAME_DIR=
if [ -f "$HERE/game-dir.txt" ]; then
    GAME_DIR=$(cat "$HERE/game-dir.txt")
elif [ -f "$DATA/game/vc3.xbe" ]; then
    GAME_DIR="$DATA/game"
elif [ -f "$HOME/work/vc3-game/vc3.xbe" ]; then
    GAME_DIR="$HOME/work/vc3-game"
else
    SRC="${VC3_SOURCE:-}"
    case "${1:-}" in *.squashfs|*.chd) SRC=$1; shift ;; esac
    [ -n "$SRC" ] || for f in "$HERE/$SOURCE_FILE" "$HOME/Downloads/$SOURCE_FILE" \
                              "$HERE/$DISC_FILE" "$HOME/Downloads/$DISC_FILE"; do
        [ -f "$f" ] && { SRC=$f; break; }
    done
    WANT="\"$SOURCE_FILE\" (SHA-256 $SOURCE_SHA256) or the arcade disc \"$DISC_FILE\" (SHA-256 $DISC_SHA256)"
    if [ -z "$SRC" ] || [ ! -f "$SRC" ]; then
        say "Virtua Cop 3 needs your own $WANT. Put it in $HERE and start the game again."
        exit 1
    fi
    echo "checking $SRC" >&2
    case "$(sha "$SRC")" in
        "$SOURCE_SHA256"|"$DISC_SHA256") ;;
        *) say "$SRC is not the $WANT this release is made for."; exit 1 ;;
    esac
    echo "unpacking $SRC into $DATA/game" >&2
    mkdir -p "$DATA" && rm -rf "$DATA/game.tmp"
    if ! "$HERE/squashfs-unpack" "$SRC" "$DATA/game.tmp" ||
       [ "$(sha "$DATA/game.tmp/vc3.xbe")" != "$XBE_SHA256" ]; then
        rm -rf "$DATA/game.tmp"
        say "Could not unpack $SRC (see the log in $HERE)."
        exit 1
    fi
    mv "$DATA/game.tmp" "$DATA/game"
    echo "imported; $SRC is no longer needed" >&2
    GAME_DIR="$DATA/game"
fi
[ -f "$GAME_DIR/vc3.xbe" ] || { say "no vc3.xbe in $GAME_DIR"; exit 1; }
