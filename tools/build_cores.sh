#!/bin/sh
# Builds the static RetroArch cores used by VERTEX inside the vertex-build
# image.  WORK holds the checkouts (see docs/BUILDING.md for the revisions).
#   WORK=/path/to/libretro tools/build_cores.sh
set -e
cp "$(dirname "$0")/cores.txt" "${WORK:?set WORK}/libs.txt"
IMG="${DOCKER:-docker} run --rm --init -v ${WORK:?set WORK}:/l -w /l vertex-build bash -c"
$IMG '
set -e
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
b() { make -C "$1" -f "$2" platform=libnx -j4 > "/l/$3.log" 2>&1 && echo "$3 built"; }
b libretro-fceumm Makefile.libretro fceumm
b snes9x/libretro Makefile snes9x
b gambatte-libretro Makefile.libretro gambatte
b Genesis-Plus-GX Makefile.libretro genesis_plus_gx
b pcsx_rearmed Makefile.libretro pcsx_rearmed
b beetle-pce-fast-libretro Makefile mednafen_pce_fast
b stella2014-libretro Makefile stella2014
b picodrive Makefile.libretro picodrive
mkdir -p mgba/b && cd mgba/b
cmake .. -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DBUILD_LIBRETRO=ON -DSKIP_LIBRARY=ON -DBUILD_SHARED=OFF -DBUILD_STATIC=ON -DUSE_EPOXY=OFF > /l/mgba.log 2>&1
make -j4 mgba_libretro >> /l/mgba.log 2>&1 && echo "mgba built"
cd /l/RetroArch && mkdir -p /l/nro
while read -r name lib; do
  cp -f "/l/$lib" libretro_libnx.a
  make -f Makefile.libnx clean > /dev/null 2>&1 || true
  make -f Makefile.libnx -j4 LIBRETRO="$name" APP_TITLE="$name" > "/l/ra_$name.log" 2>&1
  mv retroarch_switch.nro "/l/nro/${name}_libretro_libnx.nro" && echo "$name.nro"
done < /l/libs.txt'
