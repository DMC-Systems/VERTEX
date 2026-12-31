# Feasibility analysis

Date: 2026-12-31. Target: unpatched Switch V1, firmware 23.6.0 (read from the console; first stated as 22.5.0), Atmosphère 1.12.3, hekate, emuMMC.
"Verified" below means verified in source code or by a build. Nothing in this document has been verified on a console yet.

## Result

VERTEX is feasible on Horizon OS as a replacement for the HOME menu. It is a system environment on top of Horizon, not a new kernel.

| Question | Answer | Basis |
| --- | --- | --- |
| Does Atmosphère support the firmware? | Yes, 1.12.3 supports 23.6.0 | [Atmosphère releases](https://github.com/Atmosphere-NX/Atmosphere/releases) |
| Can the HOME menu be replaced without touching system files? | Yes. Atmosphère loads `/atmosphere/contents/0100000000001000/exefs.nsp` instead of qlaunch | Established mechanism, used by [uLaunch](https://github.com/XorTroll/uLaunch) |
| Can native games be listed, started, suspended and resumed? | Yes, through `ns` and `am`, with Horizon's own account and launch checks | uLaunch uSystem, which VERTEX builds on |
| Can the HOME button lead back to VERTEX? | Yes. The replacement receives the HOME message as system applet | same |
| Can emulators run without a game entry? | Yes, as library applets. Applets have much less memory than applications | uLoader; the memory limit still needs a hardware check per core |
| Can the interface be fully independent of Nintendo's UI? | Yes for everything VERTEX draws itself | own renderer |
| Which Nintendo dialogs stay? | Error viewer, controller pairing, album, network and account set-up, user picker and keyboard inside games | they are library applets called by Horizon or games |
| Can the console start directly into VERTEX? | Yes, after hekate and the Atmosphère boot logo. The first Nintendo logo is part of the firmware's early boot and is not changed | |
| Will firmware updates break it? | Possibly. A new firmware needs a matching Atmosphère and possibly a new VERTEX build | the boot guard returns to the original menu |

## Decisions

1. **uLaunch's `uSystem` is the base of the system service.** Writing a new system applet would repeat years of reverse engineering. The user interface is not taken over; VERTEX has its own shell.
2. **Own boot guard.** Atmosphère's `override_key` does not help here because the first qlaunch start is always overridden. VERTEX therefore checks for L + Minus, counts failed starts and refuses to run on sysMMC.
3. **Own renderer on OpenGL ES 3** instead of a UI toolkit, for the glow effects at 60 fps. The frame rate on hardware is unknown until the first test.
4. **RetroArch cores as separate NROs.** One proven frontend gives save states, controller mapping and shaders for all systems.
5. **NSP and XCI are recognised, not installed.** Installing them needs ticket and signature handling. The specification forbids bypassing licence checks, so this stays out until there is a clean way.
