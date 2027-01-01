// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <vertex/identify.hpp>
#include <vertex/library.hpp>
#include <functional>
#include <string>
#include <vector>

namespace vertex {

// Name and metadata by cartridge checksum, from tools/build_gamedb.py.
struct DbEntry { std::string name, genre, developer; int year = 0, players = 0; };
class GameDb {
public:
    bool open(const std::string &path);
    bool lookup(Platform p, uint32_t crc, DbEntry &out) const;
    // Arcade sets are known by their file name: the key is the checksum of "mslug".
    bool lookup_set(Platform p, const std::string &set, DbEntry &out) const;
    size_t size() const { return count_; }
private:
    std::string path_;
    size_t count_ = 0;
    uint64_t strings_ = 0;
};

enum class ImportStatus { Added, Duplicate, NeedsPlatform, BiosAdded, Staged, Rejected };

struct ImportResult {
    ImportStatus status = ImportStatus::Rejected;
    std::string game_id;
    std::string error;                   // stable code, translated by the UIs
    std::vector<Platform> candidates;
    std::vector<std::string> missing;    // files a cue sheet refers to
    Identification ident;
};

class Importer {
public:
    Importer(Library &lib, const GameDb &db) : lib_(lib), db_(db) {}

    // Takes ownership of temp_path on Added/BiosAdded, leaves it otherwise.
    ImportResult import_file(const std::string &temp_path, const std::string &original_name, Platform forced = Platform::Unknown);

    // A folder holding one .cue/.gdi/.m3u plus everything it refers to.
    ImportResult import_disc_set(const std::string &temp_dir, const std::string &set_name, Platform forced = Platform::Unknown);

    std::function<void(const Game &)> on_added;   // queue a cover download

    // For games that are unpacked from an archive. All may stay empty.
    std::function<uint64_t()> free_space;                                   // bytes
    std::function<bool(const std::string &, uint64_t)> create_big_file;     // above 4 GiB
    std::function<bool()> go_on;                                            // false stops

private:
    ImportResult register_game(Game g, const Identification &id);
    Library &lib_;
    const GameDb &db_;
};

bool is_known_bios(const std::string &file_name);

}
