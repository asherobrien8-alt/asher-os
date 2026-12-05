#!/usr/bin/env bash
# Asher OS build script.
#
#   ./build.sh assets            make the plain assets only (build/assets/.rockbox)
#   ./build.sh classic           iPod Classic 6th/7th gen
#   ./build.sh video             iPod Video 5th gen (30/60/80 GB, 2005)
#   ./build.sh video55           iPod Video 5.5th gen (late 2006 "Enhanced")
#   ./build.sh nano3g            iPod nano 3rd gen
#   ./build.sh sim               desktop simulator (Classic screen) for testing on your PC
#   ./build.sh all               the four iPod builds
#
# Finished zips land in dist/. Unzip one onto the root of the iPod.
# iPod builds need the Rockbox ARM compiler on PATH (see docs/BUILD.md).
set -euo pipefail
cd "$(dirname "$0")"
ROOT=$PWD
JOBS=$(nproc 2>/dev/null || echo 4)
VER=$(grep -o 'ASHER_OS_VERSION "[^"]*"' source/apps/asher/asher_ui.h | cut -d'"' -f2)

convttf() {
    [ -x build/convttf ] && return
    mkdir -p build
    gcc -O2 -o build/convttf source/tools/convttf.c $(pkg-config --cflags --libs freetype2) -lm
}

assets() {
    convttf
    python3 assets/make_assets.py --out build/assets --convttf build/convttf
}

build_one() {        # name, configure args, extra defines
    local name=$1 conf=$2 defs=${3:-}
    local dir=build/$name
    rm -rf "$dir" && mkdir -p "$dir"
    (cd "$dir" && ../../source/tools/configure $conf >/dev/null)
    if [ -n "$defs" ]; then
        sed -i "s/^export EXTRA_DEFINES=.*/export EXTRA_DEFINES=$defs/" "$dir/Makefile"
    fi
    make -C "$dir" -j"$JOBS"
    [ "$name" = sim ] && { make -C "$dir" install; cp -r build/assets/.rockbox "$dir/simdisk/"; return; }
    make -C "$dir" zip
    # rockbox.zip + the Asher OS assets on top = the finished install
    rm -rf "$dir/pkg" && mkdir "$dir/pkg"
    (cd "$dir/pkg" && unzip -q ../rockbox.zip && cp -r "$ROOT/build/assets/.rockbox" .)
    mkdir -p dist
    local out="$ROOT/dist/AsherOS_${VER}_${name}.zip"
    rm -f "$out"
    (cd "$dir/pkg" && zip -qr9 "$out" .rockbox)
    echo "made $out"
}

target() {
    case $1 in
        classic) build_one classic "--target=ipod6g --type=n" ;;
        video)   build_one video   "--target=ipodvideo --ram=64 --type=n" "-DASHER_VIDEO_GEN=50" ;;
        video55) build_one video55 "--target=ipodvideo --ram=64 --type=n" "-DASHER_VIDEO_GEN=55" ;;
        nano3g)  build_one nano3g  "--target=ipodnano3g --type=n" ;;
        sim)     build_one sim     "--target=ipod6g --type=s" ;;
        *) echo "unknown target: $1"; exit 1 ;;
    esac
}

case ${1:-} in
    assets) assets ;;
    all)    assets; for t in classic video video55 nano3g; do target $t; done ;;
    "")     sed -n '2,13p' "$0"; exit 1 ;;
    *)      assets; target "$1" ;;
esac
