#!/usr/bin/env python3
"""Create the SD card package:  package.py <version> <dir with *_libretro_libnx.nro>"""
import hashlib
import pathlib
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
version, cores = sys.argv[1], pathlib.Path(sys.argv[2])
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

missing = [str(p) for p in files.values() if not p.is_file()]
if missing:
    sys.exit("missing: " + ", ".join(missing))

FORBIDDEN = {".nca", ".xci", ".nsz", ".xcz", ".keys", ".tik", ".cert", ".bios", ".sfc", ".gba", ".gb", ".nes", ".iso", ".cue"}
assert not [n for n in files if pathlib.PurePosixPath(n).suffix in FORBIDDEN]

out = ROOT / "dist" / f"VERTEX-{version}.zip"
out.parent.mkdir(exist_ok=True)
sums = []
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    for name, path in sorted(files.items()):
        data = path.read_bytes()
        info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, data)
        sums.append(f"{hashlib.sha256(data).hexdigest()}  {name}")
    z.writestr(zipfile.ZipInfo("vertex/cores/filters/Scanline2x.filt", (2026, 1, 1, 0, 0, 0)), "filter = scanline2x\n")
    z.writestr(zipfile.ZipInfo("vertex/version.txt", (2026, 1, 1, 0, 0, 0)), version + "\n")
    z.writestr(zipfile.ZipInfo("vertex/SHA256SUMS", (2026, 1, 1, 0, 0, 0)), "\n".join(sums) + "\n")
print(out, f"{out.stat().st_size / 1e6:.1f} MB,", hashlib.sha256(out.read_bytes()).hexdigest())
