// SPDX-License-Identifier: GPL-2.0-only
#include <vertex/platform.hpp>

namespace vertex {

const std::vector<PlatformInfo> &all_platforms() {
    using P = Platform; using S = Support;
    static const std::vector<PlatformInfo> table = {
        {P::Unknown, "unknown", "Unknown", "?", "", S::Recognised, "", "", "", false, ""},
        {P::Switch, "switch", "Nintendo Switch", "Switch", "Switch", S::Native, "", "", "", false, "nsp xci nsz xcz"},
        {P::NES, "nes", "Nintendo Entertainment System", "NES", "Nintendo", S::CoreBuilt, "fceumm", "Nintendo - Nintendo Entertainment System", "", false, "nes fds unf unif"},
        {P::SNES, "snes", "Super Nintendo", "SNES", "Nintendo", S::CoreBuilt, "snes9x", "Nintendo - Super Nintendo Entertainment System", "", false, "sfc smc swc fig"},
        {P::N64, "n64", "Nintendo 64", "N64", "Nintendo", S::CoreBuilt, "mupen64plus_next", "Nintendo - Nintendo 64", "", false, "n64 z64 v64"},
        {P::GB, "gb", "Game Boy", "GB", "Nintendo", S::CoreBuilt, "gambatte", "Nintendo - Game Boy", "", false, "gb"},
        {P::GBC, "gbc", "Game Boy Color", "GBC", "Nintendo", S::CoreBuilt, "gambatte", "Nintendo - Game Boy Color", "", false, "gbc"},
        {P::GBA, "gba", "Game Boy Advance", "GBA", "Nintendo", S::CoreBuilt, "mgba", "Nintendo - Game Boy Advance", "", false, "gba"},
        {P::NDS, "nds", "Nintendo DS", "NDS", "Nintendo", S::CoreBuilt, "melonds", "Nintendo - Nintendo DS", "", false, "nds"},
        {P::N3DS, "3ds", "Nintendo 3DS", "3DS", "Nintendo", S::Experimental, "dekopon", "Nintendo - Nintendo 3DS", "", false, "3ds cci"},
        {P::GameCube, "gc", "GameCube", "GC", "Nintendo", S::Experimental, "nezumiiruka", "Nintendo - GameCube", "", false, "gcm iso rvz gcz"},
        {P::Wii, "wii", "Wii", "Wii", "Nintendo", S::Experimental, "nezumiiruka", "Nintendo - Wii", "", false, "wbfs iso rvz"},
        {P::WiiU, "wiiu", "Wii U", "Wii U", "Nintendo", S::Experimental, "cemu", "Nintendo - Wii U", "", false, "wua wux wud"},
        {P::PS1, "ps1", "PlayStation", "PS1", "PlayStation", S::CoreBuilt, "pcsx_rearmed", "Sony - PlayStation", "scph5500.bin,scph5501.bin,scph5502.bin", false, "cue bin iso chd pbp m3u img"},
        {P::PSP, "psp", "PlayStation Portable", "PSP", "PlayStation", S::CoreBuilt, "ppsspp", "Sony - PlayStation Portable", "", false, "iso cso pbp chd"},
        {P::PS2, "ps2", "PlayStation 2", "PS2", "PlayStation", S::Experimental, "yadokari", "Sony - PlayStation 2", "scph39001.bin", true, "iso chd cso"},
        {P::MasterSystem, "sms", "Master System", "SMS", "Sega", S::CoreBuilt, "genesis_plus_gx", "Sega - Master System - Mark III", "", false, "sms"},
        {P::MegaDrive, "md", "Mega Drive", "MD", "Sega", S::CoreBuilt, "genesis_plus_gx", "Sega - Mega Drive - Genesis", "", false, "md gen smd bin"},
        {P::GameGear, "gg", "Game Gear", "GG", "Sega", S::CoreBuilt, "genesis_plus_gx", "Sega - Game Gear", "", false, "gg"},
        {P::SegaCD, "segacd", "Mega-CD", "Mega-CD", "Sega", S::CoreBuilt, "genesis_plus_gx", "Sega - Mega-CD - Sega CD", "bios_CD_E.bin,bios_CD_U.bin,bios_CD_J.bin", true, "cue iso chd m3u"},
        {P::Sega32X, "32x", "Mega Drive 32X", "32X", "Sega", S::CoreBuilt, "picodrive", "Sega - 32X", "", false, "32x"},
        {P::Saturn, "saturn", "Sega Saturn", "Saturn", "Sega", S::Experimental, "yabasanshiro", "Sega - Saturn", "mpr-17933.bin,sega_101.bin,sega1003.bin,sega_100.bin,sega_100a.bin,mpr-18100.bin,hisaturn.bin,vsaturn.bin", true, "cue chd iso"},
        {P::Dreamcast, "dc", "Dreamcast", "DC", "Sega", S::CoreBuilt, "flycast", "Sega - Dreamcast", "dc_boot.bin,dc_flash.bin", false, "gdi cdi chd"},
        {P::Arcade, "arcade", "Arcade", "Arcade", "Arcade", S::CoreBuilt, "fbneo", "FBNeo - Arcade Games", "", false, "zip"},
        {P::NeoGeo, "neogeo", "Neo Geo", "Neo Geo", "Arcade", S::CoreBuilt, "fbneo", "FBNeo - Arcade Games", "neogeo.zip", true, "zip"},
        {P::Atari2600, "a2600", "Atari 2600", "2600", "Atari", S::CoreBuilt, "stella2014", "Atari - 2600", "", false, "a26"},
        {P::PCEngine, "pce", "PC Engine", "PCE", "NEC", S::CoreBuilt, "mednafen_pce_fast", "NEC - PC Engine - TurboGrafx 16", "", false, "pce"},
        {P::PCEngineCD, "pcecd", "PC Engine CD", "PCE-CD", "NEC", S::CoreBuilt, "mednafen_pce_fast", "NEC - PC Engine CD - TurboGrafx-CD", "syscard3.pce", true, "cue chd"},
    };
    return table;
}

const Emulator *emulator(const PlatformInfo &p) {
    static const Emulator table[] = {
        {"dekopon", "Dekopon", "switch/dekopon", "", "", false},
        {"nezumiiruka", "Nezumiiruka", "switch/nezumiiruka", "", "", false},
        {"cemu", "Cemu", "switch/cemu", "", "-g", true},
        {"yadokari", "ARMSX2", "switch/yadokari", "bios", "", false},
        {"yabasanshiro", "YabaSanshiro", "switch/yabasanshiro", "bios", "--game", false},
    };
    for (auto &e : table) if (std::string_view(p.core) == e.name) return &e;
    return nullptr;
}

bool needs_full_memory(const PlatformInfo &p) {
    for (std::string_view c : {"mupen64plus_next", "melonds", "ppsspp", "flycast", "fbneo"}) if (c == p.core) return true;
    return emulator(p) != nullptr;
}

const PlatformInfo &info(Platform p) { return all_platforms()[static_cast<size_t>(p)]; }

Platform platform_from_key(std::string_view key) {
    for (const auto &i : all_platforms()) if (key == i.key) return i.id;
    return Platform::Unknown;
}

}
