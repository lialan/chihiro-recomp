#!/usr/bin/env bash
# The Meta Quest release of a game: its APK (quest/build.sh, version set),
# README.txt (games/<id>/README-quest.txt) and the licences of what the APK
# carries, zipped, with a .sha256. No game files: the app imports the
# player's SOURCE_FILE (game.conf) on its first start.
#
#   scripts/package-quest.sh <id> <version>     e.g. hotd3 0.1.1
#       -> build-quest-release/<PREFIX>Recomp-v<version>-Quest.zip
#
# Needs what quest/build.sh needs (the lifted code, the Android SDK and NDK,
# $DEPS). Signed with CHIHIRO_KEYSTORE when set, else this machine's debug
# key (an update installs over an earlier APK only with the same key).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ID="${1:?usage: $0 <id> <version>}"; VER="${2:?usage: $0 <id> <version>}"
. "$ROOT/games/$ID/game.conf"
[ -f "$ROOT/games/$ID/README-quest.txt" ] || { echo "no games/$ID/README-quest.txt" >&2; exit 1; }
DEPS="${DEPS:-$HOME/Downloads/VR/deps}"
SDL_SRC="${SDL_SRC:-$DEPS/SDL2-2.32.10}"
ZSTD_SRC="${ZSTD_SRC:-$DEPS/zstd-1.5.7}"
NAME="${ENV_PREFIX}Recomp"                     # HOTD3Recomp
BUILD="$ROOT/build-quest-release"
OUT="$BUILD/$NAME"
mkdir -p "$BUILD"

# The game's release key (~/.android/<id>-release.keystore, its password in
# <id>-release.password, alias <id>) unless CHIHIRO_KEYSTORE names another:
# every release of an app must carry the same key for updates to install.
KS="$HOME/.android/$ID-release.keystore"
if [ -z "${CHIHIRO_KEYSTORE:-${VC3_KEYSTORE:-}}" ] && [ -f "$KS" ]; then
    export CHIHIRO_KEYSTORE="$KS" CHIHIRO_KEY_ALIAS="$ID"
    CHIHIRO_KEYSTORE_PASSWORD="$(cat "$HOME/.android/$ID-release.password")"
    export CHIHIRO_KEYSTORE_PASSWORD
fi

QUEST_VERSION="$VER" APK_OUT="$BUILD/$APK.apk" "$ROOT/quest/build.sh" "$ID"
BT="$(ls -d "${ANDROID_SDK_ROOT:-$HOME/Library/Android/sdk}"/build-tools/* | tail -1)"
GOT="$("$BT/aapt" dump badging "$BUILD/$APK.apk" | sed -n "s/.*versionName='\([^']*\)'.*/\1/p")"
[ "$GOT" = "$VER" ] || { echo "$APK.apk is version $GOT, not $VER" >&2; exit 1; }
[ -n "${CHIHIRO_KEYSTORE:-${VC3_KEYSTORE:-}}" ] || echo "note: signed with the debug key (no CHIHIRO_KEYSTORE)"
"$BT/apksigner" verify --print-certs "$BUILD/$APK.apk" | grep -E 'Signer #1 certificate (DN|SHA-256)'

rm -rf "$OUT" && mkdir -p "$OUT/licenses"
mv "$BUILD/$APK.apk" "$OUT/"
cp "$ROOT/games/$ID/README-quest.txt" "$OUT/README.txt"
cp "$SDL_SRC/LICENSE.txt" "$OUT/licenses/SDL2-LICENSE.txt"
cp "$DEPS/oxr/META-INF/LICENSE" "$OUT/licenses/OpenXR-SDK-LICENSE.txt"
cp "$ZSTD_SRC/LICENSE" "$OUT/licenses/zstd-LICENSE.txt"
cp "$ROOT/external/xboxrecomp/LICENSE" "$OUT/licenses/xboxrecomp-LICENSE.txt"
[ -d "$ROOT/external/xboxrecomp/LICENSES" ] && cp -R "$ROOT/external/xboxrecomp/LICENSES" "$OUT/licenses/xboxrecomp-LICENSES"
cp "$ROOT/third_party/README.md" "$OUT/licenses/third-party-assets.md"

ZIP="$BUILD/$NAME-v$VER-Quest.zip"
rm -f "$ZIP"
(cd "$BUILD" && zip -qrX "$ZIP" "$NAME")
(cd "$BUILD" && shasum -a 256 "$(basename "$ZIP")" > "$ZIP.sha256")
echo "built $ZIP ($(du -h "$ZIP" | cut -f1)); no game data included"
