// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <vertex/platform.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace vertex {

enum class SwitchContent { None, Base, Update, AddOn, Unspecified };

struct Identification {
    Platform platform = Platform::Unknown;
    bool by_content = false;                // header matched, not just the extension
    std::vector<Platform> candidates;       // set when the user has to decide
    std::string internal_title;             // from the header, may be empty
    std::string serial;                     // game code, may be empty
    std::string inner_name;                 // ROM inside a ZIP
    uint32_t crc32 = 0;                     // of the cartridge data (0: not computed)
    SwitchContent switch_content = SwitchContent::None;
    std::string error;                      // unsafe or damaged file

    bool ambiguous() const { return platform == Platform::Unknown && !candidates.empty(); }
    bool ok() const { return platform != Platform::Unknown && error.empty(); }
};

// original_name supplies the extension; path may point to a temporary file.
Identification identify(const std::string &path, const std::string &original_name, bool hash = true);

// File names referenced by a .cue, .m3u or .gdi (as written in the sheet).
std::vector<std::string> sheet_references(const std::string &text, const std::string &ext);

}
