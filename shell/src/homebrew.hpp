// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>
#include <vector>

namespace vertex {

struct Homebrew { std::string path, name, author, version; };

// NRO files directly in `dir` or one folder below, with their own metadata.
std::vector<Homebrew> scan_homebrew(const std::string &dir);
bool homebrew_icon(const std::string &nro, std::string &jpeg);

}
