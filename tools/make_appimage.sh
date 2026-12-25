#!/bin/sh
# Packs a built final-mutiny into an AppImage, the one-file Linux program of a release (docs/CI.md, "Releases").
#
#   tools/make_appimage.sh BUILD_DIR OUTPUT [--allow-local-changes]
#
# BUILD_DIR is a build folder that holds final-mutiny, f3d.o2r (LibUltraShip's shaders, no game data) and the game pad
# list gamecontrollerdb.txt with its licence (lib/SDL_GameControllerDB); OUTPUT is the AppImage to write.
# linuxdeploy copies in the libraries the program needs that a Linux system may not have (libzip, tinyxml2, spdlog,
# fmt), leaves out those every system has its own of (the C library, OpenGL), and packs the folder. It is downloaded
# once into tools/.cache at a fixed version. THIRD-PARTY-NOTICES.txt (tools/third_party_notices.py) goes beside the
# program: the GPL-3.0 terms of the whole, where its source is, and the licence of each library built in or carried
# along. --allow-local-changes is passed on to it, for a rehearsal from a tree with changes not in its commit.
# The AppImage holds no game data: the program writes the game's archive from the player's ROM on its first launch.
#
# Adapted from Turnbuckle Dive's tools/make_appimage.sh (MIT, Copyright (c) 2026 soulsdweeb212).
set -eu
build="$1"
out="$2"
notices_option="${3:-}"
root="$(cd "$(dirname "$0")/.." && pwd)"
cache="$root/tools/.cache"
version="1-alpha-20250213-2"
linuxdeploy="$cache/linuxdeploy-$version-x86_64.AppImage"
mkdir -p "$cache"
if [ ! -x "$linuxdeploy" ]; then
    curl -fsSL -o "$linuxdeploy.part" \
        "https://github.com/linuxdeploy/linuxdeploy/releases/download/$version/linuxdeploy-x86_64.AppImage"
    chmod +x "$linuxdeploy.part"
    mv "$linuxdeploy.part" "$linuxdeploy"
fi

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
appdir="$work/AppDir"
mkdir -p "$appdir/usr/bin"
cp "$build/final-mutiny" "$appdir/usr/bin/"
strip --strip-debug "$appdir/usr/bin/final-mutiny"
cp "$build/f3d.o2r" "$build/gamecontrollerdb.txt" "$build/gamecontrollerdb.LICENSE.txt" "$appdir/usr/bin/"

# linuxdeploy runs without FUSE (CI runners and containers have none): it unpacks itself instead. The first run copies
# in the libraries; the notices are then written for exactly those; the second run packs the folder.
deploy() {
    APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 LDAI_OUTPUT="$out" "$linuxdeploy" --appdir "$appdir" \
        --executable "$appdir/usr/bin/final-mutiny" \
        --desktop-file "$root/packaging/final-mutiny.desktop" \
        --icon-file "$root/packaging/final-mutiny.png" \
        --custom-apprun "$root/packaging/AppRun" \
        "$@"
}
deploy
python3 "$root/tools/third_party_notices.py" "$build" "$appdir" "$appdir/usr/bin/THIRD-PARTY-NOTICES.txt" \
    $notices_option
deploy --output appimage
echo "Wrote $out"
