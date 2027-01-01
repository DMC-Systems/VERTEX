// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>
#include <vertex/paths.hpp>
#include <vertex/platform.hpp>

namespace vertex {

// What the emulator of this system wrote about its last failed start, "" if nothing.
std::string emulator_error(const Paths &p, Platform platform);

// The ends of all log files that help to find a fault, as one text. Holds no
// games, saves, keys or BIOS files.
std::string collect_logs(const Paths &p);

}
