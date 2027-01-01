<div align="center">

<img src="assets/logo.png" alt="VERTEX" width="360" />

# VERTEX

**Native gaming. Integrated emulation. One seamless experience.**

[Download](https://github.com/DMC-Systems/VERTEX/releases) · [Installation](#installation) · [Features](#features) · [Screenshots](docs/GALLERY.md) · [Changelog](CHANGELOG.md)

| Version | Platform | Base |
| :-: | :-: | :-: |
| 0.1.0-alpha.8 (pre-release) | Nintendo Switch V1, firmware up to 23.6.x | Horizon OS, Atmosphère 1.12.3, uLaunch |

</div>

VERTEX replaces the HOME menu of a Nintendo Switch that runs Atmosphère. Installed Switch games keep running natively on Horizon OS, older systems are emulated, and everything appears in one controller-first library. It is an early alpha for testers who work in an emuMMC and keep a NAND backup.

<div align="center">

<img src="docs/screenshots/01-home.png" alt="VERTEX home screen" width="820" />

*Rendered on a PC with sample games. More in the [gallery](docs/GALLERY.md).*

</div>

## Installation

> [!WARNING]
> Use VERTEX only in an emuMMC and keep a complete NAND backup. Partitioning the SD card formats it, so copy everything to a computer first.

### Requirements

- Unpatched Nintendo Switch V1 with hekate
- An Atmosphère version that matches the firmware (table below)
- An SD card with about 30 GB free for the emuMMC
- `VERTEX-0.1.0-alpha.8.zip` from the [release page](https://github.com/DMC-Systems/VERTEX/releases). `VERTEX-0.1.0-alpha.8-update-from-0.1.0-alpha.4.zip` is only for a card that already has alpha.4 or alpha.5.

### Which Atmosphère?

A yellow screen right after launching usually means that Atmosphère is older than the firmware. Check the firmware in *System Settings > System* of the original system first.

| Firmware | Atmosphère |
| --- | --- |
| 22.5.0 | 1.11.2 or newer |
| 23.0.0, 23.0.1 | 1.12.0 or newer |
| 23.5.0 | 1.12.2 or newer |
| 23.6.0 | 1.12.3 or newer |

VERTEX 0.1.0-alpha.8 is built for firmware up to 23.6.x and stops on anything newer.

### 1. Prepare the card

1. Copy everything on the SD card to your computer. Partitioning formats the card.
2. Start hekate. Make sure a full backup exists: *Tools > Backup eMMC*, both *eMMC BOOT0 & BOOT1* and *eMMC RAW GPP*. Copy it to the computer.
3. *Tools > Partition SD Card*. Give the *emuMMC (RAW)* slider at least the size of the internal storage (29 GB on a V1) and leave Android and Linux at 0. hekate backs the files up and restores them only if they are about 1.2 GB or less in total; it must show "Your files will be backed up and restored!".
4. Back in the main menu: *emuMMC > Create emuMMC > SD Partition*, pick the partition. hekate enables it when it is done. The *emuMMC* window must now show the type *SD Raw Partition* instead of "emuMMC is disabled".
5. Start Atmosphère through the emuMMC entry **without VERTEX**. In *System Settings > System* the version must end with `E`. Start one of your games once.

Alternative without partitioning: with more than 30 GB free, skip step 3 and choose *SD File* in step 4. The card is not formatted; it is somewhat slower.

Games stored on the SD card and mods are not copied into an emuMMC by hekate. Restore `/atmosphere/contents` from your copy to keep mods.

#### Keep the emuMMC offline

The emuMMC is a copy of the console, including the Nintendo account. Atmosphère only blocks the telemetry servers by default. Copy [`extras/atmosphere/hosts/emummc.txt`](extras/atmosphere/hosts/emummc.txt) to `/atmosphere/hosts/emummc.txt` to block Nintendo's servers in the emuMMC only. eShop, updates and online play stop working there. This list covers the known servers and is no guarantee; flight mode is the safest choice.

### 2. Install VERTEX

1. If `/atmosphere/contents/0100000000001000` already exists on the card (uLaunch or a theme), copy that folder to the computer and then move it out of the way. Only one HOME menu replacement can be active.
2. Unzip the package onto the root of the card. It adds `/vertex`, `/lib/uamrt.dnro`, `/switch/VERTEX-Recovery.nro` and `/atmosphere/contents/0100000000001000/exefs.nsp`. hekate, Atmosphère and your games stay unchanged.
3. Start the emuMMC entry. The VERTEX boot animation appears after the Atmosphère logo.

### 3. Switch VERTEX off

Any one of these restores the original HOME menu:

- **Hold L + Minus** from the Atmosphère logo until the console restarts.
- In VERTEX: *Power > Original HOME menu*.
- Automatic: after three failed starts in a row.
- On a computer, or with hekate *Tools > USB Tools > SD Card*: rename `/atmosphere/contents/0100000000001000/exefs.nsp` to `exefs.nsp.vertex-off`.

Switch it on again with *VERTEX Recovery* in the homebrew menu, or by renaming the file back.

#### If VERTEX does not start at all

A black screen or an Atmosphère error before the animation: hold the power button for 12 seconds, start hekate, connect USB, rename the file as above. sysMMC is not affected at any time.

### 4. Remove VERTEX

Remove `/atmosphere/contents/0100000000001000/exefs.nsp` (and `exefs.nsp.vertex-off`), `/switch/VERTEX-Recovery.nro`, `/lib/uamrt.dnro` and `/vertex`. **`/vertex` contains your ROMs and emulator saves**; copy `/vertex/games` and `/vertex/saves` first. Put a previous HOME menu folder back if you moved one away.

### 5. Update VERTEX

On the console (from alpha.4 on): *Store > Updates* shows a new version with its notes and installs it with one button. The package comes from GitHub, if there is a public release, or from your PC: start the server under *Store > Install games* and upload the ZIP in the browser. VERTEX checks every file, restarts and goes back to the previous version by itself if the new one fails to start three times.

With a card reader: unzip the new package over the old one. Games, saves and settings are not part of the package and stay. VERTEX never updates Horizon OS, Atmosphère or hekate.

### 6. BIOS files and emulators

VERTEX contains no BIOS files. Use files from your own devices and send them through the VERTEX Store page like a game; VERTEX puts them in the right place.

| System | File | Needed? |
| --- | --- | --- |
| PlayStation 2 | the BIOS of your PS2, any file name (4 MB) | yes |
| Saturn | `mpr-17933.bin` or `sega_101.bin` | yes |
| Neo Geo | `neogeo.zip` | yes |
| Dreamcast | `dc_boot.bin`, `dc_flash.bin` | optional |
| PlayStation, Mega-CD, PC Engine CD, FDS | see the game page in VERTEX | partly |
| Wii U | `/switch/cemu/keys.txt`, only for encrypted WUD/WUX images | no for WUA and unpacked games |

- **N64, DS, PSP, Dreamcast, arcade, Neo Geo, 3DS, GameCube, Wii, Wii U, PS2 and Saturn** need more memory than a HOME menu applet may use. VERTEX starts them in the process of an installed Switch game if Horizon lets one start, without changing the game, its saves or its mods. Without such a game they run as an applet with the same memory, and HOME closes the emulator instead of pausing it. Save in the emulator first.
- Arcade and Neo Geo games must be ZIP sets for a current FinalBurn Neo, with their original file name.
- 3DS games must be decrypted `.3ds` or `.cci` files. Encrypted files and `.cia` are refused.
- Games can be sent inside a `.zip` or `.7z` with one game in it. VERTEX unpacks them if the emulator cannot do it. `.rar` archives and discs of several files have to be unpacked on the PC.
- 3DS, GameCube, Wii, Wii U, PS2 and Saturn run in emulators of their own. Their settings and saves are in `/switch/<emulator>` and are shared by all profiles.

### 7. Report a problem

Send `/vertex/state` (frame times, last fallback reason, shell errors), `/vertex/system/*.log` and, after an Atmosphère error, the newest file from `/atmosphere/crash_reports` or `/atmosphere/fatal_reports`. Error reports can contain the console's serial-related data, so do not post them publicly.

### Troubleshooting

| Problem | Solution |
| --- | --- |
| Yellow screen right after launching | Atmosphère is older than the firmware. Install a matching version, see the table above. |
| Original HOME menu appears | VERTEX switched itself off. The reason is in `/vertex/state/last_fallback.txt`; enable it again with VERTEX Recovery. |
| Switch games are missing | Games on the internal storage are hidden. Turn on *Settings > Games & emulators > Show games on the internal storage*. |
| An emulator closes right after the start | VERTEX shows an error code if there is one. DS, PSP, N64, Dreamcast and arcade can then be started with little memory. |
| An emulated game is too slow | 3DS, GameCube, Wii, Wii U, PS2 and Saturn are at the limit of a Switch V1. VERTEX does not overclock the console. |
| The installer address does not open | Console and computer must be in the same network, and flight mode must be off. |
| eShop or online play does not work | Expected when the server block for the emuMMC is installed. |

## Features

### Library

<img src="docs/screenshots/02-library.png" alt="Library with platform filters" width="820" />

- Switch games and imported games side by side, with favourites, search and sorting
- Games on the internal storage are hidden by default and can be shown again; nothing is deleted
- Suspend and resume for Switch games

### Album

<img src="docs/screenshots/04-album.png" alt="Album with pictures and videos" width="820" />

- Pictures and videos captured in Switch games, and screenshots of VERTEX and the emulators
- Full-screen view, filter and delete; videos open in the console's own album

### Emulation

- Cores for NES, SNES, Game Boy, Game Boy Color, Game Boy Advance, Master System, Game Gear, Mega Drive, Mega-CD, 32X, PlayStation, PC Engine and Atari 2600
- New: Nintendo 64, Nintendo DS, PSP, Dreamcast, arcade and Neo Geo
- Experimental: Nintendo 3DS, GameCube, Wii, Wii U, PlayStation 2 and Saturn

### VERTEX Store

<img src="docs/screenshots/05-store.png" alt="Network installer" width="820" />

- Send your own games from a browser in the same network, protected by a PIN
- The system is recognised automatically, covers are added when available
- NSP and XCI files are recognised but not installed

### Control center and settings

<img src="docs/screenshots/06-control-center.png" alt="Control center" width="820" />

- Wi-Fi, flight mode, brightness, volume, controllers, screenshot and power
- Software update page with the notes of the new version and one button to install
- German and English interface, five accent colours

### Safety

- Runs in the emuMMC only and refuses sysMMC by default
- L + Minus or three failed starts bring the original HOME menu back
- Never updates Horizon OS, Atmosphère or hekate

## Development status

| State | What |
| --- | --- |
| Tested on a console | alpha.2 starts into VERTEX and shows its menus (Switch V1, firmware 23.6.0, emuMMC) |
| Tested on a PC | Interface, library, game import, web store, launch configuration |
| Compiled only | album access, hiding of internal games, all emulators, starting emulators in the process of a game, sound, suspend and resume |
| Not included | NSP/XCI installation, file manager, overclocking, video playback inside VERTEX |

The [compatibility matrix](docs/COMPATIBILITY.md) lists every function.

## Documentation

| Document | Content |
| --- | --- |
| [Installation (German)](docs/INSTALL.de.md) | the guide above in German |
| [Gallery](docs/GALLERY.md) | all screens |
| [Compatibility](docs/COMPATIBILITY.md) | test state and supported systems |
| [Architecture](docs/ARCHITECTURE.md) | how the parts work together |
| [Feasibility](docs/FEASIBILITY.md) | what is possible on Horizon OS and what is not |
| [Browser version](docs/BROWSER.md) | trying the interface without a console |
| [Roadmap](docs/ROADMAP.md), [development brief](docs/DEVELOPMENT.md) | plans and goals |
| [Changelog](CHANGELOG.md) | all versions |

## Building from source

See [docs/BUILDING.md](docs/BUILDING.md) for the toolchain, the tests and the package script.

## Disclaimer

VERTEX is an independent project by DMC Systems. It is not affiliated with or endorsed by Nintendo, Sony, Sega or any other trademark owner. It contains no games, BIOS files, system files or keys. VERTEX is licensed under [GPL-2.0-only](LICENSE); third-party components and their licences are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
