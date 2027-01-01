#!/bin/sh
# Builds the stand-alone emulators on a Linux host that has devkitPro in
# $DEVKITPRO.  WORK holds the recursive checkouts, see docs/BUILDING.md.
#   WORK=/path/to/ports tools/build_emulators.sh [name...]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(cd "${WORK:?set WORK}" && pwd)
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITA64="$DEVKITPRO/devkitA64" PATH="$DEVKITPRO/tools/bin:$DEVKITPRO/devkitA64/bin:$DEVKITPRO/portlibs/switch/bin:$PATH"
for p in "$HERE"/patches/emulators/*.patch; do
  d="$W/$(basename "$p" .patch)"
  [ -d "$d" ] && git -C "$d" apply --check "$p" 2>/dev/null && git -C "$d" apply "$p"
done || true
T=-DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake
mkdir -p "$W/out"
cd "$W"
for n in ${*:-yabasanshiro nezumiiruka yadokari uamrt dekopon cemu}; do
  case $n in
  yabasanshiro)
    cmake -S yabasanshiro-nx/yabause -B yabasanshiro-nx/build -DCMAKE_TOOLCHAIN_FILE="$W/yabasanshiro-nx/yabause/src/nx/nx-toolchain.cmake" -DYAB_PORTS=nx -DCMAKE_BUILD_TYPE=Release
    make -C yabasanshiro-nx/build -j4; f=yabasanshiro-nx/build/yabasanshiro.nro ;;
  nezumiiruka)
    cmake -S nezumiiruka -B nezumiiruka/build/switch -G Ninja "$T" -DCMAKE_BUILD_TYPE=Release
    cmake --build nezumiiruka/build/switch --target nezumiiruka_nro; f=$(find nezumiiruka/build/switch -name nezumiiruka.nro) ;;
  yadokari)
    cmake -S ARMSX2-NX -B ARMSX2-NX/build -G Ninja "$T" -DCMAKE_BUILD_TYPE=Release -DUSE_OPENGL=OFF -DUSE_VULKAN=OFF -DUAM_ROOT="$W/uam"
    cmake --build ARMSX2-NX/build; f=$(find ARMSX2-NX/build ARMSX2-NX/bin -name yadokari.nro | head -1) ;;
  uamrt)   # needs rustc with rust-src, cbindgen, meson, mako; $W/mesa is a clone of Mesa 26.3.0
    sed -i "s#file:///home/user/ports/mesa#file://$W/mesa#" libuamrt/subprojects/mesa.wrap
    (cd libuamrt && cross/rust/build-std-sysroot.sh && { [ -d build-dnro ] || meson setup build-dnro --cross-file cross/switch-dnro.cross -Druntime=true -Ddnro=true -Ddlink_dir="$W/libnx-dlink"; } && ninja -C build-dnro)
    f=libuamrt/build-dnro/source/uamrt.dnro ;;
  dekopon)
    cmake -S dekopon -B dekopon/build/switch -G Ninja "$T" -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DENABLE_VULKAN=OFF \
      -DDEKO3D_EX_ROOT="$W/deko3d-ex" -DDLINK_ROOT="$W/libnx-dlink" -DUAMRT_ROOT="$W/libuamrt"
    cmake --build dekopon/build/switch --target citra_switch_nro; f=$(find dekopon/build/switch -name dekopon.nro) ;;
  cemu)
    # Cemu-nx expects an unpublished deko3d.  The patch brings back its own
    # workarounds for the public one; deko3d-cemu adds dkMemBlockTryCreate().
    make -C deko3d-cemu
    (cd Cemu-nx && bash dist/switch/deps/build_boost.sh && cmake -S . -B build_switch_deko -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/Toolchain-Switch.cmake" \
      -DCMAKE_BUILD_TYPE=Release -DCEMU_SWITCH_DEKO3D_RUNTIME=ON -DCEMU_RUNTIME_OUTPUT_DIR="$PWD/build_switch_deko/bin" -DENABLE_OPENGL=ON -DENABLE_VULKAN=ON \
      -DDEKO3D_INCLUDE_DIR="$W/deko3d-cemu/include" -DDEKO3D_LIBRARY="$W/deko3d-cemu/lib/libdeko3d.a" && cmake --build build_switch_deko --target CemuNro)
    f=Cemu-nx/build_switch_deko/bin/cemu_core.nro ;;
  *) echo "unknown emulator $n"; exit 1 ;;
  esac
  case $n in uamrt) cp "$f" out/uamrt.dnro ;; *) cp "$f" "out/$n.nro" ;; esac
  echo "$n built"
done
