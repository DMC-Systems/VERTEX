# Third-party components

VERTEX itself is GPL-2.0-only (see LICENSE). Source code: this repository and the revisions in docs/BUILDING.md.

| Component | Use | Licence |
| --- | --- | --- |
| [uLaunch](https://github.com/XorTroll/uLaunch) 1.2.6 | system service, loader (modified, see `system/`) | GPL-2.0 |
| [Atmosphère-libs](https://github.com/Atmosphere-NX/Atmosphere-libs) | system service | GPL-2.0 |
| [libnx](https://github.com/switchbrew/libnx) | Switch library | ISC |
| Mesa, libdrm_nouveau, curl, zlib (devkitPro portlibs) | graphics, network, compression | MIT, curl, zlib |
| [stb](https://github.com/nothings/stb), [nlohmann/json](https://github.com/nlohmann/json), [qrcodegen](https://github.com/nayuki/QR-Code-generator) | images, fonts, Ogg Vorbis, JSON, QR | MIT / public domain |
| [Inter](https://github.com/rsms/inter) (subset) | font | OFL-1.1 |
| [MuseScore_General](https://musescore.org/en/handbook/3/soundfonts-and-sfz-files) sound font | instruments heard in the menu music and boot sound; only the recording is shipped | MIT |
| [Lucide](https://github.com/lucide-icons/lucide) (subset) | icons | ISC |
| [libretro-database](https://github.com/libretro/libretro-database) (converted to `games.vxdb`) | game names by checksum | CC BY-SA 4.0 |
| [RetroArch](https://github.com/libretro/RetroArch) | emulator frontend in every core file | GPL-3.0 |
| fceumm, gambatte, pcsx_rearmed, mednafen_pce_fast, stella2014 | cores | GPL-2.0 |
| mGBA | core | MPL-2.0 |
| snes9x, Genesis Plus GX | cores | **non-commercial** |
| PicoDrive | core | **non-commercial** (MAME-style) |

## Before a public release

The snes9x, Genesis Plus GX and PicoDrive licences forbid commercial use, and their static combination with the GPL-3.0 RetroArch frontend is legally disputed. For private testing this does not matter. For a public release these three files should be left out, or users should install them themselves.

No Nintendo files, keys, ROMs or BIOS files are part of VERTEX. "Nintendo Switch" and the names of other systems are trademarks of their owners; VERTEX is not affiliated with them.
