#!/usr/bin/env python3
"""Build the checksum -> game name database from a libretro-database checkout.

usage: build_gamedb.py <libretro-database> <out.vxdb>
The data is CC BY-SA 4.0, see docs/THIRD_PARTY.md.
"""
import os, re, struct, sys

SYSTEMS = {
    "Nintendo - Nintendo Entertainment System": "nes", "Nintendo - Family Computer Disk System": "nes",
    "Nintendo - Super Nintendo Entertainment System": "snes", "Nintendo - Nintendo 64": "n64",
    "Nintendo - Game Boy": "gb", "Nintendo - Game Boy Color": "gbc", "Nintendo - Game Boy Advance": "gba",
    "Nintendo - Nintendo DS": "nds", "Sega - Master System - Mark III": "sms", "Sega - Game Gear": "gg",
    "Sega - Mega Drive - Genesis": "md", "Sega - 32X": "32x", "Atari - 2600": "a2600",
    "NEC - PC Engine - TurboGrafx 16": "pce",
}

def games(path):
    if not os.path.exists(path):
        return
    text = open(path, encoding="utf-8", errors="replace").read()
    for block in re.split(r"\ngame \(\n", text)[1:]:
        crcs = re.findall(r"\bcrc \"?([0-9A-Fa-f]{8})", block)
        fields = dict(re.findall(r'^\s*(\w+) "?(.*?)"?$', block, re.M))
        yield [int(c, 16) for c in crcs], fields

def main(src, out):
    records = {}
    for system, key in SYSTEMS.items():
        for crcs, f in games(f"{src}/metadat/no-intro/{system}.dat"):
            for c in crcs:
                records[key, c] = {"name": f.get("name", "")}
        for folder, field in (("genre", "genre"), ("developer", "developer"), ("releaseyear", "releaseyear"), ("maxusers", "users")):
            for crcs, f in games(f"{src}/metadat/{folder}/{system}.dat"):
                for c in crcs:
                    if (key, c) in records and f.get(field):
                        records[key, c][folder] = f[field]
    strings, index, seen = bytearray(), [], {}
    for (key, crc), r in records.items():
        cols = [key, r["name"], r.get("genre", ""), r.get("developer", ""), r.get("releaseyear", ""), r.get("maxusers", "")]
        line = ("\t".join(c.replace("\t", " ")[:120] for c in cols) + "\n").encode()
        if line not in seen:
            seen[line] = len(strings)
            strings += line
        index.append((crc, seen[line]))
    index.sort()
    with open(out, "wb") as f:
        f.write(b"VXDB" + struct.pack("<II", 1, len(index)))
        for rec in index:
            f.write(struct.pack("<II", *rec))
        f.write(strings)
    print(f"{len(index)} checksums, {os.path.getsize(out) / 1e6:.1f} MB")

main(*sys.argv[1:])
