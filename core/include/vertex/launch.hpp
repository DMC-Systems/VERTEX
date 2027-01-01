// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <vertex/library.hpp>
#include <vertex/settings.hpp>
#include <string>

namespace vertex {

enum class LaunchError { None, NotLaunchable, NoCore, CoreMissing, RomMissing, BiosMissing, KeyMissing, WriteFailed };

struct LaunchPlan {
    LaunchError error = LaunchError::None;
    bool native = false;
    uint64_t title_id = 0;
    std::string nro, argv;          // homebrew launch
    std::string detail;             // missing file for error messages
    bool application = false;       // needs the memory of a full application
    bool standalone = false;        // cannot run as an applet at all
    bool wide = false;              // 39-bit address space
};

// Decides how a game starts and writes the RetroArch configuration for it.
// The user's own /retroarch configuration is never touched.
LaunchPlan plan_launch(const Paths &p, const Game &g, const Settings &s, const std::string &profile_id);
// Where a BIOS file of a system belongs, and the first one that is present ("" if none).
std::string bios_path(const Paths &p, const PlatformInfo &pi, const std::string &name);
std::string find_bios(const Paths &p, const PlatformInfo &pi);
std::string retroarch_config(const Paths &p, const Game &g, const Settings &s, const std::string &profile_id);

}
