// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace vertex {

enum class Platform {
    Unknown, Switch, NES, SNES, N64, GB, GBC, GBA, NDS, N3DS, GameCube, Wii, WiiU,
    PS1, PSP, PS2, MasterSystem, MegaDrive, GameGear, SegaCD, Sega32X, Saturn,
    Dreamcast, Arcade, NeoGeo, Atari2600, PCEngine, PCEngineCD, Count
};

// How far support really goes. Never upgrade a value without evidence.
enum class Support {
    Native,      // runs directly on Horizon
    CoreBuilt,   // core compiled for Horizon and shipped, no hardware result yet
    Experimental, // compiled and shipped, speed or compatibility on a Switch V1 is known to be limited
    Recognised,  // files are identified, but there is no core in this release
};

struct PlatformInfo {
    Platform id;
    const char *key;            // stable id for paths and JSON
    const char *name;
    const char *short_name;
    const char *vendor;         // library filter group
    Support support;
    const char *core;           // libretro core or stand-alone emulator, "" if none
    const char *thumbnails;     // libretro thumbnail system name
    const char *bios;           // comma separated file names, "" if none
    bool bios_required;
    const char *extensions;     // space separated
};

// Emulators that are no libretro cores. They live in /vertex/emulators and keep
// their own settings and saves in the folder their project defines.
struct Emulator {
    const char *name;           // file name without .nro
    const char *title;
    const char *data;           // below the SD card root
    const char *bios;           // folder below data for BIOS files, "" if none
    const char *option;         // in front of the game path, "" if none
    bool wide;                  // needs a 39-bit address space
};
const Emulator *emulator(const PlatformInfo &p);   // null for libretro cores
// Cores that need more memory than a library applet gets.
bool needs_full_memory(const PlatformInfo &p);

const PlatformInfo &info(Platform p);
Platform platform_from_key(std::string_view key);
const std::vector<PlatformInfo> &all_platforms();

}
