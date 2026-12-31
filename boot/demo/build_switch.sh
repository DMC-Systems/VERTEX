#!/bin/sh
# Builds out/vertex-boot-demo.nro. Run inside devkitpro/devkita64 from the repo root:
#   docker run --rm -v "$PWD:/work" -w /work devkitpro/devkita64 sh demo/build_switch.sh
set -e
DKP=/opt/devkitpro; P=$DKP/portlibs/switch; CXX=$DKP/devkitA64/bin/aarch64-none-elf-g++
ARCH="-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE"
mkdir -p out/switch/romfs
cp assets/*.png out/switch/romfs/
for s in src/boot_animation demo/switch_main; do
  $CXX $ARCH -std=gnu++20 -O2 -Wall -Wextra -Wno-psabi -fno-exceptions -fno-rtti -ffunction-sections -D__SWITCH__ \
    -Isrc -isystem third_party -isystem $DKP/libnx/include -isystem $P/include -c $s.cpp -o out/switch/$(basename $s).o
done
$CXX $ARCH -specs=$DKP/libnx/switch.specs -Wl,--gc-sections out/switch/*.o \
  -L$P/lib -L$DKP/libnx/lib -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lnx -lm -o out/switch/demo.elf
$DKP/tools/bin/nacptool --create "VERTEX Boot Demo" "DMC Systems" "0.1.0" out/switch/demo.nacp
$DKP/tools/bin/elf2nro out/switch/demo.elf out/vertex-boot-demo.nro --nacp=out/switch/demo.nacp --romfsdir=out/switch/romfs
