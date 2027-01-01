# Changelog

## 0.1.0-alpha.9 (2027-01-01)

Compiled and tested on a PC, not yet tested on a console.

- Cemu: the loader did not grant the two cache system calls Cemu needs for its graphics memory (`0x5D`, `0x5E`) but reported them as available. Horizon ends a process that makes such a call, which fits a Wii U game that closes at once without an error code. The calls are granted now, and the loader reports only the calls it really grants
- The store page in the browser offers the logs of the console as a download, so the SD card can stay in the console
- Encrypted Wii U images (`.wux`, `.wud`) without a key are refused with an explanation. Before, Cemu closed without a word
- After a failed Wii U start VERTEX shows the message of the emulator
- RetroArch writes a log to `/vertex/state/logs`

## 0.1.0-alpha.8 (2027-01-01)

Compiled and tested on a PC, not yet tested on a console.

- The large emulators (DS, 3DS, PSP, Wii U, N64, Dreamcast, GameCube, Wii, PS2, Saturn, arcade) no longer need an installed Switch game or a game card. If there is no title that Horizon lets start, they run as an applet with the memory of an application. HOME then closes the emulator instead of pausing it
- A start that ends within ten seconds is reported as failed

## 0.1.0-alpha.7 (2027-01-01)

Compiled and tested on a PC, not yet tested on a console.

- Switch entries whose game data cannot be read, which showed a title ID instead of a name, are hidden. Nothing is deleted
- Such entries are never used to start one of the large emulators
- If the launch version check fails for every installed title, the emulators now start anyway. Before, DS, PSP, Wii U and the other large systems stopped with error 2016-0172
- If a start still fails, VERTEX shows the error code, and the cores (DS, PSP, N64, Dreamcast, arcade) can be started with little memory instead

## 0.1.0-alpha.6 (2027-01-01)

Compiled and tested on a PC, not yet tested on a console.

- Games inside a `.zip` or `.7z` are unpacked during the upload if their emulator cannot open archives, and their system is recognised from the content. Before, a 3DS game in a `.7z` led to a question without Nintendo 3DS in the list
- If VERTEX still has to ask for the system, it offers every system except arcade and Neo Geo, whose sets are recognised by name
- Encrypted 3DS files and `.rar` archives are refused with an explanation
- Long checks no longer end with a lost connection in the browser

## 0.1.0-alpha.5 (2027-01-01)

Compiled and tested on a PC, not yet tested on a console.

- Large games in ZIP files (Nintendo DS, Nintendo 64) are checked piece by piece and no longer need up to 130 MB of memory. This is the most likely cause of the three times alpha.3 closed with error 2345-0008 while files were being sent
- ZIP files with games larger than 64 MB are accepted
- If the console runs out of memory during an upload, a cover download or an update, only that step fails; the menu keeps running
- If the menu still has to stop, the reason is written to `/vertex/state/shell_error.txt`

## 0.1.0-alpha.4 (2027-01-01)

Compiled and tested on a PC, not yet tested on a console. No game has been started with the new emulators yet.

- New systems as RetroArch cores: Nintendo 64, Nintendo DS, PSP, Dreamcast, arcade and Neo Geo
- New systems as stand-alone emulators, marked experimental: Nintendo 3DS, GameCube, Wii, Wii U, PlayStation 2 and Sega Saturn
- Large emulators start with the memory of a full application by borrowing the process of an installed Switch game; the game, its saves and its mods are not changed
- HOME pauses such an emulator and the same game continues from the library
- Arcade and Neo Geo sets are recognised by their file name and get their real title; PS2 BIOS files are recognised by content
- Software update page under Store > Updates: shows a new version with its notes and installs it on request. Packages come from GitHub (public releases only) or from a PC through the installer page
- An update that does not start three times in a row is taken back automatically
- Settings > Games & emulators: faster Nintendo DS emulation (experimental)
- Boot sound in time with the boot animation, leading straight into the menu music
- Menu music (2:47 minutes, endless) in all menus, silent in games and emulators
- Settings > Audio: background music on/off, music volume, boot sound on/off

## 0.1.0-alpha.3 (2027-01-01)

Compiled and tested on a PC, not yet tested on a console.

- Removed the side bar on the home screen; profile and quick menu moved to the top bar
- Added an album for pictures and videos, including screenshots of VERTEX and the emulators
- Games on the internal storage are hidden by default, with a switch in the settings
- The focus stays on the page when a filter removes the focused entry
- Added a server block list for the emuMMC

## 0.1.0-alpha.2 (2026-12-31)

Started on a Switch V1 with firmware 23.6.0 and Atmosphère 1.12.3.

- Support for firmware up to 23.6.x
- Documented which Atmosphère version each firmware needs

## 0.1.0-alpha.1 (2026-12-31)

First package, never started on a console.

- HOME menu replacement with boot guard and recovery app
- Login, profiles, home, library, game details, store, control center and settings
- Import of games over the local network, emulator cores for ten system groups
