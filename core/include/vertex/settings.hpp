// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <vertex/paths.hpp>
#include <cstdint>
#include <string>

namespace vertex {

struct Settings {
    std::string language = "auto";      // auto, de, en
    uint32_t accent = 0x9B3DFF;         // 0xRRGGBB
    bool sounds = true;
    bool music = true;                  // menu music, never heard in games
    float music_volume = .7f;           // 0..1
    bool boot_sound = true;
    bool boot_animation = true;
    bool online_metadata = true;        // cover download from the libretro thumbnail server
    bool setup_done = false;
    bool show_internal_games = false;   // Switch games stored on the console itself
    // emulation
    bool auto_save_state = false;       // resume where the game was left
    bool crt_filter = false;
    bool integer_scale = false;
    bool show_fps = false;
    bool rewind = false;
    bool auto_update_check = true;      // ask GitHub once a day, nothing is installed without a button
    bool nds_turbo = false;             // recompiling Nintendo DS core, faster but untested
    int aspect = 0;                     // 0 core provided, 1 full screen

    void load(const Paths &p);
    bool save(const Paths &p) const;
};

}
