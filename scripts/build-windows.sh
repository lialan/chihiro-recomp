#!/usr/bin/env bash
# Build a game for Windows x64 as one self-contained exe, and package it:
# build-win64/<PREFIX>Recomp-Windows/ (the exe, README.txt, licenses/) and
# build-win64/<PREFIX>Recomp-v<version>-Windows.zip (+ .sha256), with no game
# data. The exe imports only Windows' own DLLs and the GPU driver's
# vulkan-1.dll; it unpacks the player's one game file itself.
#
#   scripts/build-windows.sh [id] [--no-lift]       (id: a folder in games/, default hotd3)
#
# Cross-compiles with MinGW-w64 (x86_64-w64-mingw32-gcc, UCRT) from macOS or
# Linux, or builds in an MSYS2 UCRT64 shell. Needs:
#   WIN64_DEPS   a ucrt64 prefix with SDL2, zstd, zlib, vulkan-headers and
#                vulkan-loader (MSYS2's mingw-w64-ucrt-x86_64-* packages from
#                https://repo.msys2.org/mingw/ucrt64/; default
#                ~/Downloads/VR/deps/windows-ucrt64-chihiro/ucrt64)
#   WIN64_LICENSES  optional: another share/licenses folder, for the
#                winpthreads and libgcc notices if WIN64_DEPS lacks them
#   glslc        on PATH, or the Android NDK's (CHIHIRO_GLSLC to name it)
#   the game's XBE to lift (its folder: <PREFIX>_GAME_DIR, see game.conf),
#                unless --no-lift and games/<id>/generated is already there.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
LIFT=1
ARGS=()
for a in "$@"; do
    case "$a" in --no-lift) LIFT=0 ;; *) ARGS+=("$a") ;; esac
done
[ ${#ARGS[@]} -gt 0 ] || ARGS=(hotd3)
. "$ROOT/scripts/game.sh" "${ARGS[@]}"
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

VERSION="${CHIHIRO_VERSION:-0.1.0}"
BUILD="${CHIHIRO_WIN_BUILD_DIR:-$ROOT/build-win64}"
CC="${CC:-x86_64-w64-mingw32-gcc}"
PY="$ROOT/.venv/bin/python"
[ -x "$PY" ] || PY="$(command -v python3)"
command -v "$CC" >/dev/null || die "missing $CC (brew install mingw-w64, or MSYS2's mingw-w64-x86_64-gcc)"

case "$(uname -s)" in
    MINGW*|MSYS*)
        DEPS="${WIN64_DEPS:-$(cygpath -m /ucrt64)}"
        TOOLCHAIN=() ;;
    *)
        DEPS="${WIN64_DEPS:-$HOME/Downloads/VR/deps/windows-ucrt64-chihiro/ucrt64}"
        TOOLCHAIN=(-DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/toolchains/mingw64.cmake" -DWIN64_DEPS="$DEPS") ;;
esac
[ -f "$DEPS/include/vulkan/vulkan.h" ] && [ -f "$DEPS/lib/libvulkan.dll.a" ] \
    || die "no Vulkan headers/loader in $DEPS (mingw-w64-x86_64-vulkan-headers, -vulkan-loader)"
for f in lib/libSDL2.a lib/libzstd.a lib/libz.a; do
    [ -f "$DEPS/$f" ] || die "no $f in $DEPS (SDL2, zstd and zlib, static)"
done

GLSLC="${CHIHIRO_GLSLC:-$(command -v glslc || ls -d "$HOME"/Library/Android/sdk/ndk/*/shader-tools/*/glslc "$HOME"/Android/Sdk/ndk/*/shader-tools/*/glslc 2>/dev/null | tail -1 || true)}"
[ -n "$GLSLC" ] && [ -x "$GLSLC" ] || die "no glslc (the Vulkan SDK's, or the Android NDK's shader-tools); set CHIHIRO_GLSLC"

if [ "$LIFT" = 1 ]; then
    "$ROOT/scripts/lift.sh" "$GAME"
fi
# The import's hashes are compiled in (win_import.c): they must be game.conf's.
for h in "$SOURCE_SHA256" "$XBE_SHA256" ${DISC_SHA256:+"$DISC_SHA256"}; do
    grep -q "$h" "$ROOT/runtime/src/host/win_import.c" \
        || die "runtime/src/host/win_import.c does not have game.conf's hash $h"
done
compgen -G "$GAME_ROOT/generated/*.c" >/dev/null || die "no lifted code in $GAME_ROOT/generated (run without --no-lift)"

# Pipeline recipes harvested from play on this platform: packaged,
# so a first launch compiles the game's pipelines right after the import,
# before play, instead of hitching in play. CHIHIRO_VULKAN_PACKAGED_RECIPES
# names a file; unset, every .recipes in games/<id>/pipeline-cache/windows/,
# joined; empty: none. Per platform: a recipe names its depth format, which
# differs (MoltenVK has no D24). (Made from the game's shaders: out of git.)
if [ "${CHIHIRO_VULKAN_PACKAGED_RECIPES+x}" != x ]; then
    CHIHIRO_VULKAN_PACKAGED_RECIPES=""
    RECIPE_FILES=("$ROOT/games/$GAME/pipeline-cache/windows/"*.recipes)
    if [ -f "${RECIPE_FILES[0]}" ]; then
        CHIHIRO_VULKAN_PACKAGED_RECIPES="$ROOT/games/$GAME/pipeline-cache/windows/packaged.recipes.joined"
        cat "${RECIPE_FILES[@]}" > "$CHIHIRO_VULKAN_PACKAGED_RECIPES"
        echo "packaging $(($(wc -c < "$CHIHIRO_VULKAN_PACKAGED_RECIPES"))) bytes of pipeline recipes"
    fi
fi
cmake -S "$ROOT" -B "$BUILD" -G Ninja "${TOOLCHAIN[@]}" \
    -DCMAKE_C_COMPILER="$CC" -DCMAKE_PREFIX_PATH="$DEPS" -DCMAKE_BUILD_TYPE=Release \
    -DCHIHIRO_RENDERER=vulkan -DCHIHIRO_GAMES="$GAME" -DCHIHIRO_GLSLC="$GLSLC" \
    -DPython3_EXECUTABLE="$PY" -DZLIB_LIBRARY="$DEPS/lib/libz.a" -DZLIB_INCLUDE_DIR="$DEPS/include" \
    -DCHIHIRO_VULKAN_PACKAGED_RECIPES="$CHIHIRO_VULKAN_PACKAGED_RECIPES"
cmake --build "$BUILD" --target "$GAME" --parallel "${JOBS:-8}"
"$PY" "$ROOT/scripts/package-windows.py" --root "$ROOT" --build "$BUILD" --deps "$DEPS" \
    --game "$GAME" --name "${ENV_PREFIX}Recomp" --title "$TITLE" \
    --xbe "$XBE" --xbe-sha256 "$XBE_SHA256" --source-file "$SOURCE_FILE" \
    --source-sha256 "$SOURCE_SHA256" --prefix "$ENV_PREFIX" --version "$VERSION" \
    ${DISC_FILE:+--disc-file "$DISC_FILE" --disc-sha256 "$DISC_SHA256"} \
    ${WIN64_LICENSES:+--license-dir "$WIN64_LICENSES"}
