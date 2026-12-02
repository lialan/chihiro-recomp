#!/usr/bin/env bash
# The Steam Frame release of a game: a folder (tarred) a player copies to
# the Frame (SteamOS, AArch64 Linux) -- the VR game (OpenXR through
# SteamVR, Vulkan) and the flat one, the launchers, the OpenXR loader
# SteamOS lacks, and the tool that imports the one game file. No game files.
#
#   scripts/package-steamframe.sh <id> <version>     e.g. vc3 0.1.1
#
# Built in an arm64 Ubuntu 24.04 container (docker; OrbStack on Apple
# Silicon runs it natively): glibc 2.39 or older symbols, SDL2 and Vulkan
# linked by SONAME against SteamOS's own, the OpenXR loader built from
# OpenXR-SDK 1.1.49 with its bundled jsoncpp (SteamOS's libopenxr_loader.a
# is an empty stub), squashfs-unpack linked statically. The lifted code
# (games/<id>/generated) must be there already (scripts/lift.sh).
#
# Pipeline recipes harvested on the Frame (games/<id>/pipeline-cache/
# steamframe/*.recipes) are packaged into both binaries, so the first start
# compiles them before play; CHIHIRO_VULKAN_PACKAGED_RECIPES overrides
# (empty: none). Steam Frame launchers exist for VC3 only (steamframe/).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ID="${1:?usage: $0 <id> <version>}"; VER="${2:?usage: $0 <id> <version>}"
. "$ROOT/games/$ID/game.conf"
NAME="${ENV_PREFIX}Recomp"
BUILD="$ROOT/build-steamframe"
OUT="$BUILD/$NAME"
IMAGE=chihiro-steamframe
[ "$ID" = vc3 ] || { echo "Steam Frame launchers exist for vc3 only" >&2; exit 1; }
compgen -G "$ROOT/games/$ID/generated/*.c" >/dev/null || { echo "no lifted code in games/$ID/generated" >&2; exit 1; }

if [ "${CHIHIRO_VULKAN_PACKAGED_RECIPES+x}" != x ]; then
    CHIHIRO_VULKAN_PACKAGED_RECIPES=""
    RECIPE_FILES=("$ROOT/games/$ID/pipeline-cache/steamframe/"*.recipes)
    if [ -f "${RECIPE_FILES[0]}" ]; then
        CHIHIRO_VULKAN_PACKAGED_RECIPES="games/$ID/pipeline-cache/steamframe/packaged.recipes.joined"
        cat "${RECIPE_FILES[@]}" > "$ROOT/$CHIHIRO_VULKAN_PACKAGED_RECIPES"
        echo "packaging $(($(wc -c < "$ROOT/$CHIHIRO_VULKAN_PACKAGED_RECIPES"))) bytes of pipeline recipes"
    else
        echo "no Steam Frame pipeline recipes: the first scenes compile in play"
    fi
fi
case "$CHIHIRO_VULKAN_PACKAGED_RECIPES" in /*) CHIHIRO_VULKAN_PACKAGED_RECIPES="${CHIHIRO_VULKAN_PACKAGED_RECIPES#"$ROOT"/}" ;; esac

docker build -q -t "$IMAGE" - >/dev/null <<'EOF'
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    clang lld cmake ninja-build python3 git ca-certificates \
    libsdl2-dev libvulkan-dev glslc spirv-tools libzstd-dev zlib1g-dev \
    mesa-vulkan-drivers binutils && rm -rf /var/lib/apt/lists/*
RUN git clone --depth 1 -b release-1.1.49 https://github.com/KhronosGroup/OpenXR-SDK.git /src/openxr && \
    cmake -S /src/openxr -B /src/openxr/b -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DBUILD_WITH_SYSTEM_JSONCPP=OFF \
      -DDYNAMIC_LOADER=ON -DBUILD_TESTS=OFF -DBUILD_API_LAYERS=OFF -DCMAKE_INSTALL_PREFIX=/opt/openxr && \
    cmake --build /src/openxr/b && cmake --install /src/openxr/b
EOF

mkdir -p "$BUILD"
# Run inside the container (the repo at /w): both games and the importer.
cat > "$BUILD/build-in-container.sh" <<'EOF'
set -eu
ID=$1 RECIPES=$2
common="-G Ninja -DCMAKE_BUILD_TYPE=Release -DCHIHIRO_RENDERER=vulkan -DCHIHIRO_GAMES=$ID
        -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCHIHIRO_VULKAN_PACKAGED_RECIPES=$RECIPES"
cmake -S . -B build-steamframe/flat $common >/dev/null
cmake -S . -B build-steamframe/xr $common -DCHIHIRO_XR_DESKTOP=ON \
    -DOPENXR_DIR=/opt/openxr/include -DOPENXR_LIB=/opt/openxr/lib/libopenxr_loader.so \
    '-DCMAKE_BUILD_RPATH=$ORIGIN/lib' >/dev/null
ninja -C build-steamframe/flat "$ID"
ninja -C build-steamframe/xr "$ID"
clang -O2 -static -Iruntime/src/host -Ithird_party/lzma -o build-steamframe/squashfs-unpack \
    runtime/src/host/squashfs_unpack.c runtime/src/host/squashfs_import.c \
    runtime/src/host/chd_import.c third_party/lzma/LzmaDec.c -lzstd -lz
mkdir -p build-steamframe/oxr
cp -L /opt/openxr/lib/libopenxr_loader.so.1 build-steamframe/oxr/
cp /src/openxr/LICENSE build-steamframe/oxr/OpenXR-SDK-LICENSE.txt
cp /usr/share/doc/libzstd-dev/copyright build-steamframe/oxr/zstd-copyright.txt
for b in build-steamframe/flat/$ID build-steamframe/xr/$ID build-steamframe/oxr/libopenxr_loader.so.1; do
    echo "$b: max $(objdump -T "$b" | grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1)," \
        "needs $(readelf -d "$b" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p' | tr '\n' ' ')"
done
EOF
docker run --rm -v "$ROOT":/w -w /w "$IMAGE" sh build-steamframe/build-in-container.sh "$ID" "$CHIHIRO_VULKAN_PACKAGED_RECIPES"

rm -rf "$OUT" && mkdir -p "$OUT/lib" "$OUT/licenses"
cp "$BUILD/xr/$ID" "$OUT/$ID"
cp "$BUILD/flat/$ID" "$OUT/$ID-flat"
cp "$BUILD/squashfs-unpack" "$OUT/"
cp "$BUILD/oxr/libopenxr_loader.so.1" "$OUT/lib/"
cp "$ROOT/steamframe/launch.sh" "$ROOT/steamframe/launch-flat.sh" "$ROOT/steamframe/game.sh" "$OUT/"
chmod +x "$OUT/$ID" "$OUT/$ID-flat" "$OUT/squashfs-unpack" "$OUT/launch.sh" "$OUT/launch-flat.sh"
cp "$ROOT/games/$ID/README-steamframe.txt" "$OUT/README.txt"
cp "$BUILD/oxr/OpenXR-SDK-LICENSE.txt" "$BUILD/oxr/zstd-copyright.txt" "$OUT/licenses/"
cp "$ROOT/external/xboxrecomp/LICENSE" "$OUT/licenses/xboxrecomp-LICENSE.txt"
[ -d "$ROOT/external/xboxrecomp/LICENSES" ] && cp -R "$ROOT/external/xboxrecomp/LICENSES" "$OUT/licenses/xboxrecomp-LICENSES"
cp "$ROOT/third_party/README.md" "$OUT/licenses/third-party-assets.md"

TAR="$BUILD/$NAME-v$VER-SteamFrame.tar.gz"
tar -C "$BUILD" --no-xattrs --no-mac-metadata -czf "$TAR" "$NAME" 2>/dev/null \
    || tar -C "$BUILD" -czf "$TAR" "$NAME"
echo "built $TAR ($(du -h "$TAR" | cut -f1)); no game data included"
