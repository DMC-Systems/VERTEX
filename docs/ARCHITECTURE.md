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
| `web/` | store page served by the console |
| `recovery/` | VERTEX Recovery homebrew |

## SD card layout

| Path on the card | Content |
| --- | --- |
| `/atmosphere/contents/0100000000001000/exefs.nsp` | the only file outside `/vertex` and `/switch` |
| `/vertex/bin` | shell and loader |
| `/vertex/cores` | emulator cores |
| `/vertex/games`, `/vertex/bios`, `/vertex/saves/<profile>/<system>` | user data |
| `/vertex/state` | failed start counter, last fallback reason, frame times, shell errors |
| `/vertex/system` | logs and cache of the system service |

## Boot guard

The system service counts every start. The shell reports itself healthy once it runs, which resets the counter. The original HOME menu is restored by renaming `exefs.nsp` to `exefs.nsp.vertex-off` and rebooting when

- L + Minus is held while VERTEX starts,
- three starts in a row did not become healthy, or
- the console runs on sysMMC and `/vertex/config/allow_sysmmc` does not exist.

The guard runs inside the replacement itself. A crash before the guard is not covered; see "If VERTEX does not start at all" in [INSTALL.md](INSTALL.md).

## Leaving the shell

A library applet has 15 seconds to leave. The shell sends its launch message, keeps pumping applet messages until it is asked to exit and then stops its threads. The library is written before a game starts. An upload that is running when a game starts is cancelled and must be sent again.
