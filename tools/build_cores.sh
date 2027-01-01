#!/bin/sh
# Builds the static RetroArch cores used by VERTEX inside the vertex-build
# image.  WORK holds the checkouts (see docs/BUILDING.md for the revisions).
#   WORK=/path/to/libretro tools/build_cores.sh
set -e
# melonDS-jit is a second checkout of melonDS.  Patched checkouts are left alone.
for p in "$(cd "$(dirname "$0")" && pwd)"/patches/cores/*.patch; do
  d="${WORK:?set WORK}/$(basename "$p" .patch)"
  git -C "$d" apply --check "$p" 2>/dev/null && git -C "$d" apply "$p"
done || true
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
b mupen64plus-libretro-nx Makefile mupen64plus_next
b FBNeo/src/burner/libretro Makefile fbneo
b melonDS Makefile melonds
b melonDS-jit Makefile melonds_jit
b ppsspp/libretro Makefile ppsspp
F=-DHAVE_LIBNX=1
cmake -S flycast -B flycast/b -DCMAKE_BUILD_TYPE=Release -DUSE_OPENMP=OFF -DLIBRETRO=ON -DLIBRETRO_STATIC=ON -DLIBRETRO_SUFFIX=_libnx \
  -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DNSWITCH=ON -DCFLAGS=$F -DCXXFLAGS=$F > /l/flycast.log 2>&1
cmake --build flycast/b -j4 >> /l/flycast.log 2>&1
# The static core lacks its texture transcoder; put both into one archive.
mkdir -p flycast/basis && (cd flycast/basis && aarch64-none-elf-ar x ../b/flycast_basis_transcoder.a)
cp flycast/b/flycast_libretro_libnx.a flycast/flycast_full.a && aarch64-none-elf-ar rs flycast/flycast_full.a flycast/basis/*.o* && echo "flycast built"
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
