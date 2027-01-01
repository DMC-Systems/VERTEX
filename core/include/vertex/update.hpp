// SPDX-License-Identifier: GPL-2.0-only
// VERTEX updates itself from its own package only. A package may hold VERTEX
// files and nothing else: never Horizon OS, Atmosphère or hekate.
#pragma once
#include <vertex/paths.hpp>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace vertex {

// -1, 0, 1. "0.1.0-alpha.4" < "0.1.0-alpha.10" < "0.1.0-beta.1" < "0.1.0"
int compare_versions(const std::string &a, const std::string &b);

struct UpdateInfo {
    std::string version, notes_de, notes_en;    // one point per line
    uint64_t size = 0;                          // of the package
};

// A release on GitHub that is newer than `current`.
struct Release { UpdateInfo info; std::string url, sha256; };
std::optional<Release> newest_release(const std::string &json, const std::string &current);

// Reads version and notes of a package. nullopt: not a VERTEX package.
std::optional<UpdateInfo> read_package(const std::string &zip);

inline std::string package_path(const Paths &p) { return p.update() + "/package.zip"; }

// Unpacks what differs from the installation to update/files, checks every
// checksum and marks the update as ready. The system service moves the files
// into place during the next start, before anything uses them.
// Returns "" or a stable error code. progress(done, total): false cancels.
std::string stage_update(const Paths &p, const std::string &zip, const std::string &current, const std::function<bool(uint64_t, uint64_t)> &progress);

std::string file_sha256(const std::string &path, const std::function<bool(uint64_t, uint64_t)> &progress = nullptr);

}
