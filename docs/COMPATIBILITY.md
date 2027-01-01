# Compatibility matrix

State of 0.1.0-alpha.3, built for firmware up to 23.6.x (Atmosphère 1.12.3). alpha.3 itself has not run on a console yet; on 2026-12-31 alpha.2 started into VERTEX on a real Switch V1 (firmware 23.6.0, emuMMC). Everything else is still untested on hardware.

Levels: **I** implemented, **C** compiled for the Switch, **A** automatically tested on a PC, **H** tested on hardware.

## System

| Function | I | C | A | H | Note |
| --- | :-: | :-: | :-: | :-: | --- |
| HOME menu replacement | x | x | - | x | starts into VERTEX; long-term stability unknown |
| Boot guard and fallback | x | x | - | - | experimental |
| VERTEX Recovery app | x | x | - | - | |
| Boot animation, login, profiles, home, library, details, store, control center, settings | x | x | x | - | rendered and operated with simulated input |
| Games on the internal storage hidden, switch in the settings | x | x | mock | - | only hidden, nothing is deleted or moved |
| Album: pictures and videos of Horizon and `/vertex/screenshots` | x | x | mock | - | view, filter, delete; videos play in the system album |
| Native games: list, start, suspend, resume, close | x | x | mock | - | only the UI flow is tested, with a simulated system |
| Mods in `/atmosphere/contents`, e.g. DMC EXPANSION | x | x | - | - | VERTEX does not touch them; Atmosphère loads them as before |
| Web store: PIN, upload, detection, rename, cover, delete | x | x | x | - | tested in Chrome against the PC build |
| Covers from libretro-thumbnails | x | x | - | - | needs internet; placeholder otherwise |
| Update check | x | x | - | - | checks only, never installs |
| Brightness, volume, wireless, pairing, sleep, restart, power off | x | x | mock | - | |
| Screenshot from the control center | x | x | - | - | VERTEX screens only |
| NSP/XCI installation | - | - | - | - | recognised and refused |
| File manager, themes, overclocking, own video recording, achievements | - | - | - | - | not in this version |

## Emulated systems

All cores compile and link. No game has been started with them on a console.

| System | Core | Formats | BIOS needed |
| --- | --- | --- | --- |
| NES / Famicom | fceumm | nes fds unf | FDS only |
| SNES | snes9x | sfc smc swc fig | no |
| Game Boy, Color | gambatte | gb gbc | no |
| Game Boy Advance | mgba | gba | no |
| Master System, Game Gear, Mega Drive | genesis_plus_gx | sms gg md gen smd bin | no |
| Mega-CD | genesis_plus_gx | cue iso chd m3u | yes |
| 32X | picodrive | 32x | no |
| PlayStation | pcsx_rearmed | cue bin iso chd pbp m3u | recommended |
| PC Engine, CD | mednafen_pce_fast | pce, cue chd | CD only |
| Atari 2600 | stella2014 | a26 | no |

Recognised in the library but **not supported**: N64, DS, 3DS, GameCube, Wii, PSP, PS2, Saturn, Dreamcast, Arcade. The interface says so instead of offering a start button.

Save states and resume belong to emulated games. They are not shown for native games.
