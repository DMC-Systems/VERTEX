# Development brief

## Core architecture

Target: Nintendo Switch V1, ARM64/Tegra X1, Horizon OS with Atmosphère, Hekate and EmuMMC. Evaluate devkitA64, libnx, uLaunch and compatible open-source emulators. Verify actual installed firmware and dependencies before selecting APIs. Do not switch to Android or Linux: native execution of existing installed Switch titles is essential.

Build a distinct system shell rather than a themed HOME menu. Validate native title enumeration, launch and return-to-shell early. Preserve user accounts, existing saves, docking, sleep and compatible modifications. Explain any unavoidable Horizon dialogs.

## Experience

Use the supplied VERTEX branding: black and charcoal, violet accents, silver/white typography, original icons and subtle animation. Provide boot animation, onboarding, profile selection, dashboard, unified library, store, settings, control center, file manager, notifications and power controls. Support Joy-Con, Pro Controller, touch, handheld and docked modes. UI languages: English and German.

## Games and import

- Native Switch titles: enumerate installed games, metadata, updates/DLC and launch using supported Horizon services; preserve saves and ownership checks. Detect NSP/XCI separately from emulated ROMs; do not bypass license checks.
- Emulation: evaluate native Horizon ports per platform; NES, SNES, GB/GBC/GBA, N64, DS, PS1, PSP, Sega platforms, arcade and others. Treat 3DS, GameCube, Wii and PS2 as experimental until demonstrated on hardware.
- Detect ROM type with signatures, headers and checksums, resolve ambiguous formats, support multi-file discs and compatible archives, detect duplicates and BIOS requirements.
- Import local ROMs through a common library; fetch and cache cover art and metadata using permitted providers. Use placeholders when unavailable.
- Launch the appropriate emulator/core automatically with ROM path, controller mapping, save directory and game-specific configuration; return to dashboard.
- Expose save states, rewind, fast-forward, shaders, achievements, netplay and performance controls only where supported.

## Local VERTEX Store

Enable an on-demand HTTP server only on the local network while the installer is active. Display IP, port, QR code and temporary PIN. Provide browser drag-and-drop, batch uploads, progress, free space and cancellation. Stream large files to temporary storage, validate signatures and paths, prevent traversal and archive abuse, check capacity and FAT32 constraints. Automatically register successful imports. Avoid storing secrets in repository files.

## Engineering expectations

Use modular components, English code and documentation, reproducible builds and transparent test results. Never claim that a compiled feature was tested on real hardware. Start with a feasibility proof of concept and compatibility matrix; do not develop only a mockup. Keep SysNAND unchanged, preserve existing SD contents and provide recovery/rollback before replacing HOME. Distribute only own components and redistributable dependencies.

## Suggested layout

- `src/`: system shell, launcher, library, store and services (planned)
- `assets/`: branding and design references
- `docs/`: design, decisions, testing and roadmap
- `tests/`: automated tests (planned)
- `tools/`: build and packaging (planned)

The architecture is provisional and may evolve after feasibility testing.
