#!/usr/bin/env bash
# A release of one game for macOS (Apple Silicon): <APP>.app that runs on a
# Mac with nothing installed, zipped with its licences. No game files go in.
#
#   scripts/package-macos.sh <id> <version>        e.g. hotd3 0.1.0
#
# Needs: games/<id>/generated lifted (scripts/lift.sh <id>); in $MACOS_DEPS
# (default ~/Downloads/VR/deps/macos13) SDL2 2.32 and Vulkan-Loader built
# from source with CMAKE_OSX_DEPLOYMENT_TARGET=13.0, and bin/7zz (+
# bin/7-Zip-License.txt) from the 7-Zip source (CPP/7zip/Bundles/Alone2,
# cmpl_mac_arm64.mak, MACOSX_DEPLOYMENT_TARGET=13.0) -- Homebrew's builds
# need the build machine's macOS; Homebrew's molten-vk (macOS 12+) is fine.
#
# The app's first launch asks for the one file game.conf names (SOURCE_FILE,
# checked against SOURCE_SHA256), unpacks it with the bundled 7zz into
# ~/Library/Application Support/<id>/game, checks the XBE (XBE_SHA256) and
# plays. A game with DISC_FILE also takes the arcade disc (a CHD, checked
# against DISC_SHA256), unpacked by the bundled squashfs-unpack
# (runtime/src/host/chd_import.c; zstd from the release in $ZSTD_SRC, default
# ~/Downloads/VR/deps/zstd-1.5.7, as quest/build.sh fetches it).
# HOTD3_GAME_DIR (any <PREFIX>_GAME_DIR) still points it at a folder.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ID="${1:?usage: $0 <id> <version>}"; VER="${2:?usage: $0 <id> <version>}"
. "$ROOT/games/$ID/game.conf"
: "${SOURCE_FILE:?games/$ID/game.conf has no SOURCE_FILE}"
DEPS="${MACOS_DEPS:-$HOME/Downloads/VR/deps/macos13}"
BUILD="$ROOT/build-mac-release"
NAME="$(printf '%s' "$ID" | tr '[:lower:]' '[:upper:]')Recomp"     # HOTD3Recomp
OUT="$BUILD/dist"
APP="$OUT/$NAME.app"
MVK="$(brew --prefix molten-vk)/lib/libMoltenVK.dylib"
SEVENZ="$DEPS/bin/7zz"
ZSTD_SRC="${ZSTD_SRC:-$HOME/Downloads/VR/deps/zstd-1.5.7}"

# Pipeline recipes harvested from play on this platform: packaged,
# so a first launch compiles the game's pipelines right after the import,
# before play, instead of hitching in play. CHIHIRO_VULKAN_PACKAGED_RECIPES
# names a file; unset, every .recipes in games/<id>/pipeline-cache/macos/,
# joined; empty: none. Per platform: a recipe names its depth format, which
# differs (MoltenVK has no D24). (Made from the game's shaders: out of git.)
if [ "${CHIHIRO_VULKAN_PACKAGED_RECIPES+x}" != x ]; then
    CHIHIRO_VULKAN_PACKAGED_RECIPES=""
    RECIPE_FILES=("$ROOT/games/$ID/pipeline-cache/macos/"*.recipes)
    if [ -f "${RECIPE_FILES[0]}" ]; then
        CHIHIRO_VULKAN_PACKAGED_RECIPES="$ROOT/games/$ID/pipeline-cache/macos/packaged.recipes.joined"
        cat "${RECIPE_FILES[@]}" > "$CHIHIRO_VULKAN_PACKAGED_RECIPES"
        echo "packaging $(($(wc -c < "$CHIHIRO_VULKAN_PACKAGED_RECIPES"))) bytes of pipeline recipes"
    fi
fi
cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCHIHIRO_RENDERER=vulkan -DCHIHIRO_GAMES="$ID" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=ON \
    -DSDL2_DIR="$DEPS/lib/cmake/SDL2" \
    -DCHIHIRO_VULKAN_LIBRARY="$DEPS/lib/libvulkan.1.dylib" \
    -DCHIHIRO_VULKAN_INCLUDE_DIR="$DEPS/include" \
    -DCHIHIRO_VULKAN_PACKAGED_RECIPES="$CHIHIRO_VULKAN_PACKAGED_RECIPES" >/dev/null
cmake --build "$BUILD" --target "$ID"

rm -rf "$OUT"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Frameworks" \
         "$APP/Contents/Resources/vulkan/icd.d" "$OUT/licenses"
cp "$BUILD/$ID" "$APP/Contents/MacOS/$ID-bin"
cp "$DEPS/lib/libSDL2-2.0.0.dylib" "$DEPS/lib/libvulkan.1.dylib" "$MVK" \
   "$APP/Contents/Frameworks/"
cp "$SEVENZ" "$APP/Contents/MacOS/7zz"
if [ -n "${DISC_FILE:-}" ]; then
    [ -f "$ZSTD_SRC/lib/decompress/zstd_decompress.c" ] || { echo "no zstd sources in $ZSTD_SRC" >&2; exit 1; }
    clang -O2 -arch arm64 -mmacosx-version-min=13.0 -DZSTD_DISABLE_ASM=1 \
        -I"$ROOT/runtime/src/host" -I"$ROOT/third_party/lzma" -I"$ZSTD_SRC/lib" \
        -o "$APP/Contents/MacOS/squashfs-unpack" \
        "$ROOT/runtime/src/host/squashfs_unpack.c" "$ROOT/runtime/src/host/squashfs_import.c" \
        "$ROOT/runtime/src/host/chd_import.c" "$ROOT/third_party/lzma/LzmaDec.c" \
        "$ZSTD_SRC"/lib/common/*.c "$ZSTD_SRC"/lib/decompress/*.c -lz
fi
chmod -R u+w "$APP/Contents"
install_name_tool -id @rpath/libMoltenVK.dylib "$APP/Contents/Frameworks/libMoltenVK.dylib"
for rp in $(otool -l "$APP/Contents/MacOS/$ID-bin" | awk '/LC_RPATH/ { getline; getline; print $2 }'); do
    install_name_tool -delete_rpath "$rp" "$APP/Contents/MacOS/$ID-bin"
done
install_name_tool -add_rpath @executable_path/../Frameworks "$APP/Contents/MacOS/$ID-bin"
# The loader finds the driver through this manifest (VK_DRIVER_FILES).
cat > "$APP/Contents/Resources/vulkan/icd.d/MoltenVK_icd.json" <<'EOF'
{
    "file_format_version" : "1.0.0",
    "ICD": {
        "library_path": "../../../Frameworks/libMoltenVK.dylib",
        "api_version" : "1.4.0",
        "is_portability_driver" : true
    }
}
EOF

# Nothing may still point into a build machine's prefixes.
for f in "$APP/Contents/MacOS/$ID-bin" "$APP/Contents/MacOS/7zz" "$APP/Contents/Frameworks/"*.dylib \
         ${DISC_FILE:+"$APP/Contents/MacOS/squashfs-unpack"}; do
    if otool -L "$f" | tail -n +2 | grep -vE '^\s+(/usr/lib/|/System/|@rpath/)'; then
        echo "$f links outside the bundle" >&2; exit 1
    fi
done

cat > "$APP/Contents/MacOS/$NAME" <<EOF
#!/bin/bash
# Find the game (importing it from $SOURCE_FILE the first time), then play.
ID=$ID; PREFIX=$ENV_PREFIX; XBE=$XBE; TITLE="$TITLE"
XBE_SHA256=$XBE_SHA256
SOURCE_FILE="$SOURCE_FILE"; SOURCE_SHA256=$SOURCE_SHA256
DISC_FILE="${DISC_FILE:-}"; DISC_SHA256=${DISC_SHA256:-}
EOF
cat >> "$APP/Contents/MacOS/$NAME" <<'EOF'
HERE="$(cd "$(dirname "$0")" && pwd)"
SUP="$HOME/Library/Application Support/$ID"
LOGS="$HOME/Library/Logs/$ID"
mkdir -p "$SUP" "$LOGS"
alert() { osascript -e "display alert \"$TITLE\" message \"$1\" as critical" >/dev/null 2>&1; }
sha() { shasum -a 256 "$1" 2>/dev/null | awk '{print $1}'; }
ok() { [ -n "$1" ] && [ -f "$1/$XBE" ]; }

v="${PREFIX}_GAME_DIR"; DIR="${!v:-}"
ok "$DIR" || DIR="$SUP/game"
if ! ok "$DIR"; then
    WANT="$SOURCE_FILE"; [ -z "$DISC_FILE" ] || WANT="$SOURCE_FILE or $DISC_FILE"
    SRC="$(osascript -e "POSIX path of (choose file with prompt \"Choose your $WANT (only needed once)\")" 2>/dev/null)" || exit 0
    case "$(sha "$SRC")" in
        "$SOURCE_SHA256") UNPACK=("$HERE/7zz" x -y -bd -o"$SUP/game.tmp" "$SRC") ;;
        "${DISC_SHA256:-none}") UNPACK=("$HERE/squashfs-unpack" "$SRC" "$SUP/game.tmp") ;;
        *) alert "That file is not the $WANT this release is made for (SHA-256 $SOURCE_SHA256${DISC_SHA256:+ or $DISC_SHA256})."; exit 1 ;;
    esac
    osascript -e "display notification \"Unpacking the game (about 360 MB)...\" with title \"$TITLE\"" >/dev/null 2>&1
    rm -rf "$SUP/game.tmp"
    "${UNPACK[@]}" > "$LOGS/import.log" 2>&1 \
        && [ "$(sha "$SUP/game.tmp/$XBE")" = "$XBE_SHA256" ] || {
        rm -rf "$SUP/game.tmp"; alert "Could not unpack $SOURCE_FILE (see $LOGS/import.log)."; exit 1; }
    rm -rf "$SUP/game"; mv "$SUP/game.tmp" "$SUP/game"; DIR="$SUP/game"
fi
export VK_DRIVER_FILES="${VK_DRIVER_FILES:-$HERE/../Resources/vulkan/icd.d/MoltenVK_icd.json}"
v="${PREFIX}_SOUND"; export "$v"="${!v:-1}"
# The save folder main.c would pick, named: the runtime keeps its Vulkan
# pipeline cache and recipes there only when it is given one (and then
# precompiles the packaged recipes before play).
v="${PREFIX}_SAVE_DIR"; export "$v"="${!v:-$HOME/Library/Application Support/$ID-recomp}"
exec "$HERE/$ID-bin" "$DIR" > "$LOGS/$ID.log" 2>&1
EOF
chmod +x "$APP/Contents/MacOS/$NAME"

cat > "$APP/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>$NAME</string>
  <key>CFBundleDisplayName</key><string>$TITLE</string>
  <key>CFBundleIdentifier</key><string>org.alanli.$ID-recomp</string>
  <key>CFBundleExecutable</key><string>$NAME</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleVersion</key><string>$VER</string>
  <key>CFBundleShortVersionString</key><string>$VER</string>
  <key>LSMinimumSystemVersion</key><string>13.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF

# Licences of what the app carries.
cp "$ROOT/external/xboxrecomp/LICENSE" "$OUT/licenses/xboxrecomp-LICENSE.txt"
cp "$(brew --prefix molten-vk)/LICENSE" "$OUT/licenses/MoltenVK-LICENSE.txt" 2>/dev/null \
    || curl -fsSL https://raw.githubusercontent.com/KhronosGroup/MoltenVK/main/LICENSE -o "$OUT/licenses/MoltenVK-LICENSE.txt"
curl -fsSL https://raw.githubusercontent.com/libsdl-org/SDL/release-2.32.10/LICENSE.txt -o "$OUT/licenses/SDL2-LICENSE.txt"
curl -fsSL https://raw.githubusercontent.com/KhronosGroup/Vulkan-Loader/main/LICENSE.txt -o "$OUT/licenses/Vulkan-Loader-LICENSE.txt"
cp "$DEPS/bin/7-Zip-License.txt" "$OUT/licenses/7-Zip-License.txt"
if [ -n "${DISC_FILE:-}" ]; then   # squashfs-unpack: zstd's decoder; LZMA's is public domain
    cp "$ZSTD_SRC/LICENSE" "$OUT/licenses/zstd-LICENSE.txt"
fi
cp "$ROOT/games/$ID/README-macos.txt" "$OUT/README.txt"

# install_name_tool broke the signatures; sign ad hoc, inside out.
codesign --force --sign - "$APP/Contents/Frameworks/"*.dylib "$APP/Contents/MacOS/7zz" "$APP/Contents/MacOS/$ID-bin" \
    ${DISC_FILE:+"$APP/Contents/MacOS/squashfs-unpack"}
codesign --force --sign - "$APP"
codesign --verify --deep --strict "$APP"

ZIP="$BUILD/$NAME-v$VER-macOS.zip"   # as Zelda64Recompiled-v1.2.2-macOS.zip
rm -f "$ZIP"
(cd "$OUT" && ditto -c -k --norsrc --noextattr --keepParent "$NAME.app" "$ZIP" && zip -qr "$ZIP" README.txt licenses)
shasum -a 256 "$ZIP" | sed "s|$BUILD/||" > "$ZIP.sha256"
echo "built $ZIP ($(du -h "$ZIP" | cut -f1)); no game data included"
