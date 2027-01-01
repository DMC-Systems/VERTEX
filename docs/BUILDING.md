# Building

Requirements: Docker, Python 3, CMake with a C++ compiler for the desktop tests.

```sh
git submodule update --init --recursive
docker build -t vertex-build -f tools/docker/Dockerfile third_party
python3 tools/build_gamedb.py --help      # creates out/data/games.vxdb from libretro-database
WORK=/path/to/libretro tools/build_cores.sh
WORK=/path/to/ports tools/build_emulators.sh     # Linux host with devkitPro, not in Docker
CORES=/path/to/libretro/nro EMULATORS=/path/to/ports/out PPSSPP_ASSETS=/path/to/libretro/ppsspp/assets \
  PREVIOUS=dist/VERTEX-<previous>.zip tools/build_all.sh   # dist/VERTEX-<version>.zip and -update-from-<previous>.zip
```

Core sources (check these out in `$WORK`; `$WORK/libs.txt` maps core name to static library, see `tools/cores.txt`):

- [RetroArch](https://github.com/libretro/RetroArch) `3590dfa7152e1fd2366d3ddd5afacb36f5e3c7a1`
- [libretro-fceumm](https://github.com/libretro/libretro-fceumm) `dac51b8e48afffb0532190972b94e4a5aea7d6f1`
- [snes9x](https://github.com/libretro/snes9x) `af870e0e46e02c64818d02db221040cc06d4aafc`
- [gambatte-libretro](https://github.com/libretro/gambatte-libretro) `5ab5012179b54dd2f8c142f324d3e714c98cecac`
- [mgba](https://github.com/libretro/mgba) `0756cfb071bf1031b60777cfa02efa360a015c32`
- [Genesis-Plus-GX](https://github.com/libretro/Genesis-Plus-GX) `5d0164bc3f6795c84bc1f0035554743d14604acc`
- [picodrive](https://github.com/libretro/picodrive) `dbdec263599e9aed2a845899ee7e2c32ee74ef0c`
- [pcsx_rearmed](https://github.com/libretro/pcsx_rearmed) `e18c57469424764a191275868fa292da5899cb42`
- [beetle-pce-fast-libretro](https://github.com/libretro/beetle-pce-fast-libretro) `2e08e70fdb558ad865b738d48ffab5b03c4716e7`
- [stella2014-libretro](https://github.com/libretro/stella2014-libretro) `7d1361e407e63f29e52892655069e5fb4096e691`
- [mupen64plus-libretro-nx](https://github.com/libretro/mupen64plus-libretro-nx) `8623e490a8773fcb6c10f424cebbdb0ac44e88ea`
- [FBNeo](https://github.com/libretro/FBNeo) `8b3b3d8b56b079116f2fed320bf9de961234c066`
- [melonDS](https://github.com/libretro/melonDS) `e67278ed388452bce6d41b54180d26065fd65e21`, and the same again as `melonDS-jit`
- [flycast](https://github.com/flyinghead/flycast) `fca27f0acddac84e997ecf4bfb2e6e12a8df8ecc`, with submodules
- [ppsspp](https://github.com/hrydgard/ppsspp) `620267f3b3851512619a48d40d4fe31608e3ec6a`, with submodules

`build_cores.sh` applies the changes in `tools/patches/cores`.

Stand-alone emulators (recursive checkouts in `$WORK` of `build_emulators.sh`, changes in `tools/patches/emulators`):

- [yabasanshiro-nx](https://github.com/Thorhax/yabasanshiro-nx) `4b4b591b4c74c0d8d8ade7f0bb2be402327104dc`
- [nezumiiruka](https://github.com/PalindromicBreadLoaf/nezumiiruka) `a1f31fd1fe22f2936e0b3df5cfcd72946d043886`
- [dekopon](https://github.com/PalindromicBreadLoaf/dekopon) `b83657c8e13c55a15c1c73c39fa36b9ba17f5ec2`, needs [deko3d-ex](https://github.com/PalindromicBreadLoaf/deko3d-ex) `9a8cfa38845422f7261271b245562e07e605c17d`, [libnx-dlink](https://github.com/PalindromicBreadLoaf/libnx-dlink) branch `TLS-support` `32853aa62700701073c926d5e250a01e0fbfbbb7` and [libuamrt](https://github.com/PalindromicBreadLoaf/libuamrt) `a552d158237ccfff98883801e1a335db3e269923` with Mesa `mesa-26.3.0`
- [ARMSX2-NX](https://github.com/PalindromicBreadLoaf/ARMSX2-NX) `902c7c17e3a3ddc5384157d345f919c31148986b`, needs `uam` `c0d76aa9107d67edcd35a1b717ace87ee7939c68`
- [Cemu-nx](https://github.com/NaGaa95/Cemu-nx) `1ea763e1965ca86d7f4a215ddc710d1f58524104`, needs [deko3d](https://github.com/devkitPro/deko3d) `373bfd43d8b2d805fa2eb7d406dbb823032df958` as `deko3d-cemu`

After building `games.vxdb`, add the arcade names: `python3 tools/add_arcade_names.py --help`.

The finished sound files are in `audio/assets`. To render them again (needs numpy, scipy, fluidsynth, ffmpeg and `MuseScore_General_Full.sf2`, Debian package `musescore-general-soundfont-lossless`):

```sh
python3 audio/tools/make_audio.py MuseScore_General_Full.sf2 out/audio audio/assets
```

## Tests

```sh
cmake -S . -B out/host && cmake --build out/host -j4
out/host/core_tests
out/host/guard_tests                       # boot guard and update steps of the system service
out/host/shell/shell_tests out/romfs
out/host/shell/shell_render out/romfs <sample data> <output folder> [width height en]
# Browser version of the shell: docs/BROWSER.md
node tests/web_ui_test.cjs http://127.0.0.1:8080 <PIN> <output folder>   # against out/host/web_server
```
