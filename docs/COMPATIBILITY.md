# Compatibility matrix

State of 0.1.0-alpha.9, built for firmware up to 23.6.x (Atmosphère 1.12.3). alpha.7 was installed on a console through the update from GitHub; no large emulator has run there yet. alpha.8 and alpha.9 have not run on a console. alpha.3 ran on a real Switch V1 (firmware 23.6.0, emuMMC) on 2027-01-01; the H column comes from its logs and files.

Levels: **I** implemented, **C** compiled for the Switch, **A** automatically tested on a PC, **H** tested on hardware.

## System

| Function | I | C | A | H | Note |
| --- | :-: | :-: | :-: | :-: | --- |
| HOME menu replacement | x | x | - | x | starts into VERTEX; long-term stability unknown |
| Boot guard and fallback | x | x | - | - | experimental |
| VERTEX Recovery app | x | x | - | - | |
| Boot animation, login, profiles, home, library, details, store, control center, settings | x | x | x | - | rendered and operated with simulated input |
| Entries without readable game data hidden and never used to start an emulator | x | x | mock | - | the control data of four such entries failed in the logs of alpha.3 |
| Games on the internal storage hidden, switch in the settings | x | x | mock | - | only hidden, nothing is deleted or moved |
| Album: pictures and videos of Horizon and `/vertex/screenshots` | x | x | mock | - | view, filter, delete; videos play in the system album |
| Native games: list, start, suspend, resume, close | x | x | mock | - | only the UI flow is tested, with a simulated system |
| Mods in `/atmosphere/contents`, e.g. DMC EXPANSION | x | x | - | - | VERTEX does not touch them; Atmosphère loads them as before |
| Web store: PIN, upload, detection, rename, cover, delete | x | x | x | x | uploads of NES, SNES and DS games arrived with alpha.3; alpha.3 also closed three times while files were being sent, the likely cause is fixed in alpha.5 but not confirmed on hardware |
| Unpacking of `.zip` and `.7z` with one game during the upload | x | x | x | - | `.rar` is refused |
| Covers from libretro-thumbnails | x | x | - | x | needs internet; placeholder otherwise |
| Software update from GitHub or PC | x | x | x | x | alpha.7 from GitHub, reported by the tester; GitHub needs a public release; going back is only tested on a PC |
| Download of the logs in the browser | x | x | x | - | |
| Brightness, volume, wireless, pairing, sleep, restart, power off | x | x | mock | - | |
| Screenshot from the control center | x | x | - | - | VERTEX screens only |
| Boot sound and menu music | x | x | x | - | |
| Emulators in the process of an installed game (full memory), resume after HOME | x | x | mock | - | experimental |
| Emulators as an applet with the memory of an application, no installed game needed | x | x | mock | - | experimental; HOME closes the emulator |
| NSP/XCI installation | - | - | - | - | recognised and refused |
| File manager, themes, overclocking, own video recording, achievements | - | - | - | - | not in this version |

## Emulated systems

All cores and emulators compile and link. No game has been started with them on a console.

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
| Nintendo 64 | mupen64plus_next | z64 n64 v64 | no |
| Nintendo DS | melonds (interpreter; recompiler as an option) | nds | no |
| PSP | ppsspp | iso cso pbp chd | no |
| Dreamcast | flycast | gdi cdi chd cue | optional |
| Arcade | fbneo | zip 7z (FinalBurn Neo sets) | some sets |
| Neo Geo | fbneo | zip 7z (FinalBurn Neo sets) | yes, neogeo.zip |

These need the memory of a full application, see above. Stand-alone emulators, all **experimental**:

| System | Emulator | Formats | BIOS needed | Expectation on a Switch V1 |
| --- | --- | --- | --- | --- |
| Nintendo 3DS | Dekopon | 3ds cci (decrypted) | no | lighter games at best |
| GameCube, Wii | Nezumiiruka | iso gcm rvz wbfs ciso gcz | no | lighter games; many below full speed |
| Wii U | Cemu | wua wux wud rpx | keys only for encrypted images | slow |
| PlayStation 2 | ARMSX2 (Yadokari) | iso chd cso | yes | mostly slow |
| Saturn | YabaSanshiro | cue chd iso | yes | many 2D games, 3D varies |

The last column is an expectation from the projects' own notes and the hardware, not a measurement. VERTEX does not overclock the console.

Save states and resume belong to emulated games. They are not shown for native games.
