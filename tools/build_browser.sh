#!/bin/sh
# Builds the browser version of the shell into one HTML file:
#   GAMEDB=games.vxdb [ZLIB_SRC=<zlib sources>] tools/build_browser.sh
# Needs Emscripten (tested with 4.0.9), Python 3 and Pillow.
set -e
cd "$(dirname "$0")/.."
OUT=out/browser
ASSETS=$OUT/romfs
rm -rf "$ASSETS"
mkdir -p "$ASSETS/audio" "$ASSETS/boot" "$ASSETS/web" "$OUT/obj"
cp shell/assets/* "$ASSETS/"
cp boot/assets/* "$ASSETS/boot/"
cp audio/assets/*.ogg "$ASSETS/audio/"
cp "${GAMEDB:-out/data/games.vxdb}" "$ASSETS/games.vxdb"
echo "not used in the browser version" > "$ASSETS/web/index.html"
python3 tools/sample_art.py "$ASSETS/art"

FLAGS="-O2 -fwasm-exceptions -DVERTEX_SINGLE_THREAD -DVERTEX_VERSION=\"$(cat VERSION)\" -Icore/include -Ithird_party/json -Ithird_party/stb -Ithird_party/qrcodegen -Iboot/src -Ishell/src"
SRC="core/src/archive.cpp $(ls third_party/lzma/*.c | tr '\n' ' ')core/src/identify.cpp core/src/importer.cpp core/src/launch.cpp core/src/library.cpp core/src/platform.cpp core/src/report.cpp core/src/settings.cpp core/src/util.cpp"
SRC="$SRC $(ls shell/src/*.cpp) boot/src/boot_animation.cpp shell/platform/web/main.cpp shell/platform/web/webserver_web.cpp third_party/qrcodegen/qrcodegen.c"
if [ -n "$ZLIB_SRC" ]; then
  FLAGS="$FLAGS -I$ZLIB_SRC"
  for f in adler32 crc32 inflate inffast inftrees zutil; do SRC="$SRC $ZLIB_SRC/$f.c"; done
else
  FLAGS="$FLAGS --use-port=zlib"
fi
for f in $SRC; do
  o=$OUT/obj/$(basename "$f").o
  echo "$f $o"
done | xargs -P "$(nproc)" -L 1 sh -c 'case $2 in *.c) c=emcc s=;; *) c=em++ s=-std=c++20;; esac; f=$2 o=$3; exec $c $1 $s -c "$f" -o "$o"' sh "$FLAGS"
OBJ=$(for f in $SRC; do printf '%s ' "$OUT/obj/$(basename "$f").o"; done)
# shellcheck disable=SC2086
em++ $FLAGS $OBJ -o "$OUT/vertex.js" -sSINGLE_FILE=1 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sFULL_ES3=0 \
  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sMAXIMUM_MEMORY=2147483648 -sSTACK_SIZE=1048576 -sENVIRONMENT=web -sFORCE_FILESYSTEM=1 \
  -sEXPORTED_RUNTIME_METHODS=cwrap,FS,HEAP16 --embed-file "$ASSETS@/romfs"
python3 - "$OUT" <<'PY'
import pathlib, sys
out = pathlib.Path(sys.argv[1])
js = (out / "vertex.js").read_text("utf-8")
assert "</script" not in js.lower()
page = pathlib.Path("shell/platform/web/page.html").read_text("utf-8")
(out / "VERTEX.html").write_text(page.replace("/*VERTEX*/", js), "utf-8")
PY
ls -l "$OUT/VERTEX.html"
