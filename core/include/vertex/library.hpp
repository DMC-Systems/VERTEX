// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <vertex/paths.hpp>
#include <vertex/platform.hpp>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace vertex {

struct Game {
    std::string id;                 // "sw-0100152000022000" or "gba-1a2b3c4d"
    std::string title;
    Platform platform = Platform::Unknown;
    std::string file;               // relative to Paths::games(), empty for native titles
    std::string region_name;        // full No-Intro name when the checksum is known
    std::string genre, developer, publisher, description;
    int year = 0, players = 0;
    std::string cover;              // relative to Paths::covers()
    uint32_t crc32 = 0;
    uint64_t size = 0;
    int64_t added = 0;
    bool edited = false;            // user changed metadata, never overwrite automatically
    // native titles only
    uint64_t title_id = 0;
    bool launchable = true, has_update = false;
    int dlc_count = 0;
    bool cartridge = false;         // the base game lies on a game card
    bool missing = false;           // only an entry is left, its game data cannot be read
    bool internal = false;          // the base game lies on the console storage, not on SD or game card
    std::string version;
    bool native() const { return platform == Platform::Switch; }
};

struct PlayStats { int64_t last_played = 0; uint64_t seconds = 0; uint32_t launches = 0; bool favorite = false; };

enum class SortBy { Recent, Title, PlayTime, Added };

struct Query { std::string vendor; std::optional<Platform> platform; std::string genre, search; bool favorites_only = false; SortBy sort = SortBy::Recent; };

// Thread safe: the web server and the shell share one instance.
class Library {
public:
    explicit Library(Paths p) : paths_(std::move(p)) {}
    bool load();                                    // falls back to library.json.bak
    bool save();

    void set_native_games(std::vector<Game> games); // replaces all native entries
    std::vector<Game> query(const Query &q, const std::map<std::string, PlayStats> &stats) const;
    std::vector<Game> all() const;
    std::vector<std::string> genres() const;
    std::optional<Game> find(const std::string &id) const;
    std::optional<Game> find_duplicate(Platform p, uint32_t crc, uint64_t size) const;
    bool upsert(const Game &g);                     // saves
    // Deletes an imported game and its files. Save data is kept.
    // Native titles are refused, they belong to Horizon.
    bool remove(const std::string &id);
    uint64_t revision() const;
    const Paths &paths() const { return paths_; }

private:
    bool save_locked();
    Paths paths_;
    mutable std::mutex mutex_;
    std::vector<Game> games_, native_;
    uint64_t revision_ = 1;
};

// Favourites, play time and preferences of one user.
class Profile {
public:
    Profile(const Paths &p, std::string id) : path_(p.profiles() + "/" + id + ".json"), id_(std::move(id)) {}
    void load();
    bool save() const;
    PlayStats &stats(const std::string &game) { return stats_[game]; }
    const std::map<std::string, PlayStats> &all() const { return stats_; }
    const std::string &id() const { return id_; }

private:
    std::string path_, id_;
    std::map<std::string, PlayStats> stats_;
};

// Survives the shell being unloaded while an emulator runs.
struct Session { std::string game, profile; int64_t started = 0; bool full = false; };   // full: in place of an installed title
bool begin_session(const Paths &p, const Session &s);
std::optional<Session> take_session(const Paths &p);

}
