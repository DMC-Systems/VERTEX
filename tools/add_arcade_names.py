#!/usr/bin/env python3
"""Add arcade and Neo Geo set names to the game name database.

usage: add_arcade_names.py <FBNeo checkout> <in.vxdb> <out.vxdb>
The names come from the DAT files of the FBNeo project; the key of a set is the
CRC-32 of its file name ("mslug"), see GameDb::lookup_set.
"""
import glob, struct, sys, zlib
import xml.etree.ElementTree as ET

def main(src, old, out):
    data = open(old, "rb").read()
    assert data[:4] == b"VXDB"
    count = struct.unpack_from("<I", data, 8)[0]
    base = 12 + count * 8
    index, strings = [], bytearray()
    for i in range(count):
        crc, off = struct.unpack_from("<II", data, 12 + i * 8)
        end = data.index(b"\n", base + off) + 1
        if data[base + off:end].split(b"\t")[0] not in (b"arcade", b"neogeo"):
            index.append((crc, off))
    strings += data[base:]
    dat = lambda kind: ET.parse(glob.glob(f"{glob.escape(src)}/dats/*({'ClrMame Pro XML, ' + kind})*")[0]).getroot().iter("game")
    neo = {g.get("name") for g in dat("Neogeo only")}
    n = 0
    for g in dat("Arcade only"):
        if g.get("isbios") == "yes":
            continue
        name, key = g.get("name"), "neogeo" if g.get("name") in neo else "arcade"
        text = lambda t: (g.findtext(t) or "").replace("\t", " ").strip()
        year = text("year") if text("year").isdigit() else ""
        line = "\t".join([key, text("description")[:120], "", text("manufacturer")[:60], year, ""]) + "\n"
        index.append((zlib.crc32(name.lower().encode()), len(strings)))
        strings += line.encode()
        n += 1
    index.sort()
    with open(out, "wb") as f:
        f.write(b"VXDB" + struct.pack("<II", 1, len(index)))
        for rec in index:
            f.write(struct.pack("<II", *rec))
        f.write(strings)
    print(f"{n} sets, {len(index)} entries")

main(*sys.argv[1:])
