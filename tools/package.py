#!/usr/bin/env python3
"""Create the SD card packages:
package.py <version> <cores> <emulators> <PPSSPP assets> [previous full ZIP]

<cores> holds *_libretro_libnx.nro, <emulators> the output of build_emulators.sh.
With a previous ZIP, a second package holds only what changed since then."""
import hashlib
import pathlib
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
if len(sys.argv) not in (5, 6):
    sys.exit(__doc__)
version, cores, emulators, ppsspp = sys.argv[1], *map(pathlib.Path, sys.argv[2:5])
previous = sys.argv[5] if len(sys.argv) > 5 else None
UL = ROOT / "third_party/ulaunch/projects"
QLAUNCH = "atmosphere/contents/0100000000001000/"

files = {
    QLAUNCH + "exefs.nsp": UL / "uSystem/out/nintendo_nx_arm64_armv8a/release/uSystem.nsp",
    "vertex/bin/shell/main": ROOT / "out/shell/shell.nso",
    "vertex/bin/shell/main.npdm": ROOT / "out/shell/shell.npdm",
    "vertex/bin/shell/romfs.bin": ROOT / "out/shell/romfs.bin",
    "vertex/bin/loader/applet/main": UL / "uLoader/uLoader.nso",
    "vertex/bin/loader/applet/main.npdm": UL / "uLoader/uLoader_applet.npdm",
    "vertex/bin/loader/application/main": UL / "uLoader/uLoader.nso",
    "vertex/bin/loader/application/main.npdm": UL / "uLoader/uLoader_application.npdm",
    # Same loader with a 39-bit address space, for emulators that map a whole console.
    "vertex/bin/loader/application39/main": UL / "uLoader/uLoader.nso",
    "vertex/bin/loader/application39/main.npdm": UL / "uLoader/uLoader_application39.npdm",
    # Shader compiler that Dekopon loads at run time from this fixed path.
    "lib/uamrt.dnro": emulators / "uamrt.dnro",
    "switch/VERTEX-Recovery.nro": ROOT / "out/recovery/VERTEX-Recovery.nro",
    "vertex/docs/INSTALL.md": ROOT / "docs/INSTALL.md",
    "vertex/docs/INSTALL.de.md": ROOT / "docs/INSTALL.de.md",
    "vertex/docs/COMPATIBILITY.md": ROOT / "docs/COMPATIBILITY.md",
    "vertex/licenses/THIRD_PARTY.md": ROOT / "THIRD_PARTY.md",
    "vertex/licenses/GPL-2.0.txt": ROOT / "LICENSE",
}
for p in sorted((ROOT / "licenses").glob("*")):
    files["vertex/licenses/" + p.name] = p
nros = sorted(cores.glob("*_libretro_libnx.nro"))
if not nros:
    sys.exit(f"no cores in {cores}")
for p in nros:
    files["vertex/cores/" + p.name] = p
for name in ("yabasanshiro", "nezumiiruka", "yadokari", "dekopon", "cemu"):
    files[f"vertex/emulators/{name}.nro"] = emulators / f"{name}.nro"
# PPSSPP needs its own data folder in the system directory (free replacement fonts, game fixes).
for p in sorted(ppsspp.rglob("*")):
    rel = p.relative_to(ppsspp).as_posix()
    if p.is_file() and rel.split("/")[0] not in ("debugger", "upload", "themes", "ui_images", "redump.csv", "gamecontrollerdb.txt"):
        files["vertex/bios/PPSSPP/" + rel] = p

missing = [str(p) for p in files.values() if not p.is_file()]
if missing:
    sys.exit("missing: " + ", ".join(missing))

FORBIDDEN = {".nca", ".xci", ".nsz", ".xcz", ".keys", ".tik", ".cert", ".bios", ".sfc", ".gba", ".gb", ".nes", ".iso", ".cue"}
assert not [n for n in files if pathlib.PurePosixPath(n).suffix in FORBIDDEN]



def write(out, names):
    """The list of checksums always covers the complete installation."""
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for name in names:
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, files[name].read_bytes())
        for name, text in texts.items():
            z.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), text)
    print(out, f"{len(names)} files, {out.stat().st_size / 1e6:.1f} MB,", hashlib.sha256(out.read_bytes()).hexdigest())


sums = {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in sorted(files.items())}
texts = {
    "vertex/cores/filters/Scanline2x.filt": "filter = scanline2x\n",
    "vertex/whats_new.de.txt": (ROOT / "release/whats_new.de.txt").read_text(),
    "vertex/whats_new.en.txt": (ROOT / "release/whats_new.en.txt").read_text(),
    "vertex/version.txt": version + "\n",
    "vertex/SHA256SUMS": "".join(f"{h}  {n}\n" for n, h in sums.items()),
}
dist = ROOT / "dist"
dist.mkdir(exist_ok=True)
write(dist / f"VERTEX-{version}.zip", list(sums))
if previous:
    with zipfile.ZipFile(previous) as z:
        old = {n: hashlib.sha256(z.read(n)).hexdigest() for n in z.namelist() if n in sums}
        base = z.read("vertex/version.txt").decode().strip()
    write(dist / f"VERTEX-{version}-update-from-{base}.zip", [n for n in sums if sums[n] != old.get(n)])
