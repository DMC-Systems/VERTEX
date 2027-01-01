# Installation, removal and recovery

This is an alpha that **has only been started on one console so far**. Use it only in an emuMMC and keep a NAND backup.

## Which Atmosphère?

A yellow screen right after launching usually means that Atmosphère is older than the firmware. Check the firmware in *System Settings > System* of the original system first.

| Firmware | Atmosphère |
| --- | --- |
| 22.5.0 | 1.11.2 or newer |
| 23.0.0, 23.0.1 | 1.12.0 or newer |
| 23.5.0 | 1.12.2 or newer |
| 23.6.0 | 1.12.3 or newer |

VERTEX 0.1.0-alpha.9 is built for firmware up to 23.6.x and stops on anything newer.

## 1. Prepare the card

1. Copy everything on the SD card to your computer. Partitioning formats the card.
2. Start hekate. Make sure a full backup exists: *Tools > Backup eMMC*, both *eMMC BOOT0 & BOOT1* and *eMMC RAW GPP*. Copy it to the computer.
3. *Tools > Partition SD Card*. Give the *emuMMC (RAW)* slider at least the size of the internal storage (29 GB on a V1) and leave Android and Linux at 0. hekate backs the files up and restores them only if they are about 1.2 GB or less in total; it must show "Your files will be backed up and restored!".
4. Back in the main menu: *emuMMC > Create emuMMC > SD Partition*, pick the partition. hekate enables it when it is done. The *emuMMC* window must now show the type *SD Raw Partition* instead of "emuMMC is disabled".
5. Start Atmosphère through the emuMMC entry **without VERTEX**. In *System Settings > System* the version must end with `E`. Start one of your games once.

Alternative without partitioning: with more than 30 GB free, skip step 3 and choose *SD File* in step 4. The card is not formatted; it is somewhat slower.

Games stored on the SD card and mods are not copied into an emuMMC by hekate. Restore `/atmosphere/contents` from your copy to keep mods.

### Keep the emuMMC offline

The emuMMC is a copy of the console, including the Nintendo account. Atmosphère only blocks the telemetry servers by default. Copy `extras/atmosphere/hosts/emummc.txt` from the repository to `/atmosphere/hosts/emummc.txt` to block Nintendo's servers in the emuMMC only. eShop, updates and online play stop working there. This list covers the known servers and is no guarantee; flight mode is the safest choice.

## 2. Install VERTEX

1. If `/atmosphere/contents/0100000000001000` already exists on the card (uLaunch or a theme), copy that folder to the computer and then move it out of the way. Only one HOME menu replacement can be active.
2. Unzip the package onto the root of the card. It adds `/vertex`, `/lib/uamrt.dnro`, `/switch/VERTEX-Recovery.nro` and `/atmosphere/contents/0100000000001000/exefs.nsp`. hekate, Atmosphère and your games stay unchanged.
3. Start the emuMMC entry. The VERTEX boot animation appears after the Atmosphère logo.

## 3. Switch VERTEX off

Any one of these restores the original HOME menu:

- **Hold L + Minus** from the Atmosphère logo until the console restarts.
- In VERTEX: *Power > Original HOME menu*.
- Automatic: after three failed starts in a row.
- On a computer, or with hekate *Tools > USB Tools > SD Card*: rename `/atmosphere/contents/0100000000001000/exefs.nsp` to `exefs.nsp.vertex-off`.

Switch it on again with *VERTEX Recovery* in the homebrew menu, or by renaming the file back.

### If VERTEX does not start at all

A black screen or an Atmosphère error before the animation: hold the power button for 12 seconds, start hekate, connect USB, rename the file as above. sysMMC is not affected at any time.

## 4. Remove VERTEX

Remove `/atmosphere/contents/0100000000001000/exefs.nsp` (and `exefs.nsp.vertex-off`), `/switch/VERTEX-Recovery.nro`, `/lib/uamrt.dnro` and `/vertex`. **`/vertex` contains your ROMs and emulator saves**; copy `/vertex/games` and `/vertex/saves` first. The stand-alone emulators keep their saves in `/switch/cemu`, `/switch/dekopon`, `/switch/nezumiiruka`, `/switch/yabasanshiro` and `/switch/yadokari`. Put a previous HOME menu folder back if you moved one away.

## 5. Update VERTEX

On the console (from alpha.4 on): *Store > Updates* shows a new version with its notes and installs it with one button. The package comes from GitHub, if there is a public release, or from your PC: start the server under *Store > Install games* and upload the ZIP in the browser. VERTEX checks every file, restarts and goes back to the previous version by itself if the new one fails to start three times.

With a card reader: unzip the new package over the old one. Games, saves and settings are not part of the package and stay. VERTEX never updates Horizon OS, Atmosphère or hekate.

## 6. BIOS files and emulators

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

## 7. Report a problem

Send `/vertex/state` (frame times, last fallback reason, shell errors), `/vertex/system/*.log` and, after an Atmosphère error, the newest file from `/atmosphere/crash_reports` or `/atmosphere/fatal_reports`. Error reports can contain the console's serial-related data, so do not post them publicly.
