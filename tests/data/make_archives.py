#!/usr/bin/env python3
"""Creates the small 7z files for the tests from synthetic data (needs py7zr)."""
import pathlib
import py7zr

here = pathlib.Path(__file__).parent
game = bytearray(262144)
for i in range(0, len(game), 97):
    game[i] = (i * 7) & 255
game[0x100:0x104], game[0x120:0x124], game[0x4100:0x4104], game[0x418F], game[-1] = b"NCSD", (0x20).to_bytes(4, "little"), b"NCCH", 4, 0x5A
nds = bytearray(4096)
nds[0xC0:0xC4], nds[0x15C:0x15E] = bytes.fromhex("24ffae51"), bytes.fromhex("56cf")


def make(name, files, filters, **kw):
    with py7zr.SevenZipFile(here / name, "w", filters=filters, **kw) as z:
        for n, d in files:
            z.writestr(bytes(d), n)


lzma2, kart = [{"id": py7zr.FILTER_LZMA2, "preset": 6}], [("Spiele/Kärt 7.cci", game)]
make("lzma2.7z", kart, lzma2)
make("lzma.7z", kart, [{"id": py7zr.FILTER_LZMA, "preset": 6}])
make("copy.7z", kart, [{"id": py7zr.FILTER_COPY}])
make("solid.7z", [("a.txt", b"hello" * 30000), *kart, ("z.txt", b"bye")], lzma2)
make("unknown.7z", [("Kart.rom", bytes(5000))], lzma2)
make("nds.7z", [("DS.nds", nds)], lzma2)
make("bcj2.7z", kart, [{"id": py7zr.FILTER_X86}, *lzma2])
make("locked.7z", kart, [*lzma2, {"id": py7zr.FILTER_CRYPTO_AES256_SHA256}], password="test")
make("set.7z", [("201-p1.p1", b"a"), ("201-c1.c1", b"b")], lzma2)
