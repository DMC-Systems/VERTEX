# Building

Requirements: Docker, Python 3, CMake with a C++ compiler for the desktop tests.

```sh
git submodule update --init --recursive
docker build -t vertex-build -f tools/docker/Dockerfile third_party
python3 tools/build_gamedb.py --help      # creates out/data/games.vxdb from libretro-database
WORK=/path/to/libretro tools/build_cores.sh
CORES=/path/to/libretro/nro tools/build_all.sh   # dist/VERTEX-<version>.zip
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

The finished sound files are in `audio/assets`. To render them again (needs numpy, scipy, fluidsynth, ffmpeg and `MuseScore_General_Full.sf2`, Debian package `musescore-general-soundfont-lossless`):

```sh
python3 audio/tools/make_audio.py MuseScore_General_Full.sf2 out/audio audio/assets
```

## Tests

```sh
cmake -S . -B out/host && cmake --build out/host -j4
out/host/core_tests
out/host/shell/shell_tests out/romfs
out/host/shell/shell_render out/romfs <sample data> <output folder> [width height en]
# Browser version of the shell: docs/BROWSER.md
node tests/web_ui_test.cjs http://127.0.0.1:8080 <PIN> <output folder>   # against out/host/web_server
```
