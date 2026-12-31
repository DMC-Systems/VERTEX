// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace vertex {

enum class Platform {
    Unknown, Switch, NES, SNES, N64, GB, GBC, GBA, NDS, N3DS, GameCube, Wii,
    PS1, PSP, PS2, MasterSystem, MegaDrive, GameGear, SegaCD, Sega32X, Saturn,
    Dreamcast, Arcade, Atari2600, PCEngine, PCEngineCD, Count
};

// How far support really goes. Never upgrade a value without evidence.
enum class Support {
    Native,      // runs directly on Horizon
    CoreBuilt,   // core compiled for Horizon and shipped, no hardware result yet
    Recognised,  // files are identified, but there is no core in this release
};

struct PlatformInfo {
    Platform id;
    const char *key;            // stable id for paths and JSON
    const char *name;
    const char *short_name;
    const char *vendor;         // library filter group
    Support support;
    const char *core;           // libretro core name, "" if none
    const char *thumbnails;     // libretro thumbnail system name
    const char *bios;           // comma separated file names, "" if none
    bool bios_required;
    const char *extensions;     // space separated
};

const PlatformInfo &info(Platform p);
Platform platform_from_key(std::string_view key);
const std::vector<PlatformInfo> &all_platforms();

}
