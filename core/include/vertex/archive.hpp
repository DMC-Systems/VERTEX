// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace vertex {

// A single game inside a ZIP or 7z archive that has to be unpacked, because
// its emulator cannot read archives.
struct PackedGame {
    std::string name;           // file name without folders
    uint64_t size = 0;
    uint32_t index = 0;         // position in the archive
    bool seven = false;
};

// Returns true if there is such a game. Otherwise `error` tells why the archive
// cannot be used, or is empty if it is no archive or its emulator reads it.
bool find_packed_game(const std::string &path, PackedGame &out, std::string &error);

// Writes the game to `to`, which must already exist if `prepared` is set.
// Works with small buffers plus the dictionary of the archive. Returns an error
// code or "". `go_on` runs about every 64 KiB and stops the work with false.
std::string unpack_game(const std::string &path, const PackedGame &g, const std::string &to, bool prepared, const std::function<bool()> &go_on);

}
