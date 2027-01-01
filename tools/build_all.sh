#!/bin/sh
# Builds everything except the emulator cores (tools/build_cores.sh) and
# creates dist/VERTEX-<version>.zip.  Needs the image from tools/docker.
set -e
cd "$(dirname "$0")/.."
VERSION=${VERSION:-$(cat VERSION)}
export VERSION
tools/prepare_system.sh
UL='export VERSION='$VERSION' UL_DEFS="-DUL_MAJOR=1 -DUL_MINOR=2 -DUL_MICRO=6 -DUL_VERSION=\\\"1.2.6\\\""'
tools/dk.sh "$UL; make -j4 -C third_party/ulaunch/projects/uSystem && make -j4 -C third_party/ulaunch/projects/uLoader"
tools/dk.sh "$UL; make -j4 -C shell && make -C recovery"
mkdir -p out/romfs/audio out/romfs/boot out/romfs/web
cp shell/assets/* out/romfs/
cp boot/assets/* out/romfs/boot/
cp audio/assets/*.ogg out/romfs/audio/
cp "${GAMEDB:-out/data/games.vxdb}" out/romfs/games.vxdb
python3 tools/build_web.py web/logo.png out/romfs/web/index.html
tools/dk.sh "build_romfs out/romfs out/shell/romfs.bin"
python3 tools/package.py "$VERSION" "${CORES:-out/cores}"
