# Architecture

```
hekate -> Atmosphère -> Horizon OS (emuMMC)
                          |
                          +- system applet (qlaunch slot): VERTEX system service
                          |    boot guard, HOME/POWER messages, native game launch, power actions
                          |        ^ private service + applet storage
                          +- library applet: VERTEX shell
                          |    boot animation, UI, library, store web server
                          +- library applet: VERTEX loader -> RetroArch core NRO / homebrew NRO
                          +- application: the native game (started by Horizon itself)
```

| Path | Content |
| --- | --- |
| `system/overlay`, `system/patches` | VERTEX changes to uLaunch (`third_party/ulaunch`, pinned submodule) |
| `core/` | platform-independent logic: ROM identification, library, import, launch configuration, web server |
| `shell/src` | renderer, UI, screens |
| `shell/platform/switch` | Horizon OS binding |
| `shell/platform/host` | desktop binding for tests and screenshots |
| `boot/` | boot animation |
| `audio/` | boot sound and menu music: finished files and the script that composes them |
| `web/` | store page served by the console |
| `recovery/` | VERTEX Recovery homebrew |

## SD card layout

| Path on the card | Content |
| --- | --- |
| `/atmosphere/contents/0100000000001000/exefs.nsp` | the only file outside `/vertex` and `/switch` |
| `/vertex/bin` | shell and loader |
| `/vertex/cores`, `/vertex/emulators` | RetroArch cores and stand-alone emulators |
| `/vertex/games`, `/vertex/bios`, `/vertex/saves/<profile>/<system>` | user data |
| `/vertex/state` | failed start counter, last fallback reason, frame times, shell errors |
| `/vertex/update` | update that waits for the next start |
| `/vertex/system` | logs and cache of the system service |

## Starting emulators

Small cores run as a library applet with about 440 MB of memory. Larger emulators need an application. Horizon only starts applications for installed titles, so the system service overrides the code of one installed title (or game card) for a single start with the VERTEX loader and then loads the emulator into that process. The title's files, saves and mods are not touched, and the override ends with the process. Mario Kart 8 Deluxe is only used if nothing else is installed. If no title is installed, or Horizon lets none start, the system service starts the same loader as a library applet, but with the metadata (NPDM) of an application. Atmosphère's process manager and loader choose the resource limit and the memory pool by that metadata, so the applet gets about 3.2 GB. This follows from their source code and has not run on a console yet. Cemu needs a 39-bit address space and has a loader of its own (`/vertex/bin/loader/application39`).

The shell recognises a paused emulator by the ROM path in its arguments and continues it. RetroArch cores use the profile's folders in `/vertex/saves`; stand-alone emulators use `/switch/<name>`.

## Updates

`core/src/update.cpp` unpacks a package to `/vertex/update/files`, accepts only VERTEX paths, compares every SHA-256 checksum and writes `/vertex/update/ready`. Files in use cannot be replaced, so the system service moves them into place at the next start, before it uses anything, and keeps the old ones in `/vertex/update/old`. These are renames only; after a power loss the next start finishes the job. If the new version fails three starts, the old files return. The checksums protect against damage, not against a forged package: a package is trusted because it comes from the GitHub repository over HTTPS or from the person who entered the PIN.

Release files: `VERTEX-<version>.zip` (complete) and `VERTEX-<version>-update-from-<previous>.zip` (small). The release text needs the English points under `### Highlights`; German points can follow in a hidden block `<!-- de ... -->`. `release/whats_new.*.txt` holds the same points for packages sent from a PC.

## Boot guard

The system service counts every start. The shell reports itself healthy once it runs, which resets the counter. The original HOME menu is restored by renaming `exefs.nsp` to `exefs.nsp.vertex-off` and rebooting when

- L + Minus is held while VERTEX starts,
- three starts in a row did not become healthy, or
- the console runs on sysMMC and `/vertex/config/allow_sysmmc` does not exist.

The guard runs inside the replacement itself. A crash before the guard is not covered; see "If VERTEX does not start at all" in [INSTALL.md](INSTALL.md).

## Sound

`shell/src/audio.cpp` mixes the boot sound, the menu music and the menu tones. The platform pulls 48 kHz stereo blocks from a thread of its own (`SwitchSystem::audio_thread`, 4 x 512 frames), so drawing never waits for sound. The Ogg Vorbis files are kept compressed in memory and decoded block by block.

- The boot sound has two parts. `boot_rise.ogg` starts with the animation, `boot_hit.ogg` is triggered by the animation clock at the impact, so a slow frame cannot pull picture and sound apart.
- Four beats after the impact the pick-up ends and the music starts on that exact sample. It does not wait for the loading bar.
- The loop is cross-faded with an identical copy of its beginning, which hides the edges of the codec.
- Before a game, an emulator or a system window the sound fades out within 0.3 s, then the shell process ends. After a game the music fades in with another part of the piece. Over a paused game the menu has music too.

## Leaving the shell

A library applet has 15 seconds to leave. The shell sends its launch message, keeps pumping applet messages until it is asked to exit and then stops its threads. The library is written before a game starts. An upload that is running when a game starts is cancelled and must be sent again.
