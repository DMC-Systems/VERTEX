// SPDX-License-Identifier: GPL-2.0-only
#include <vertex/library.hpp>
#include <vertex/util.hpp>
#include <algorithm>
#include <json.hpp>

using nlohmann::json;

namespace vertex {

bool Paths::create() const {
    bool ok = true;
    for (auto &d : {games(), bios(), covers(), incoming(), saves(), cores(), state(), config(), profiles()}) ok = make_dirs(d) && ok;
    return ok;
}

namespace {

template <class T> T get(const json &j, const char *k, T def) {
    auto it = j.find(k);
    if (it == j.end()) return def;
    if constexpr (std::is_same_v<T, std::string>) return it->is_string() ? it->get<std::string>() : def;
    else if constexpr (std::is_same_v<T, bool>) return it->is_boolean() ? it->get<bool>() : def;
    else return it->is_number() ? it->get<T>() : def;
}

json to_json(const Game &g) {
    return {{"id", g.id}, {"title", g.title}, {"platform", info(g.platform).key}, {"file", g.file}, {"name", g.region_name},
            {"genre", g.genre}, {"developer", g.developer}, {"publisher", g.publisher}, {"description", g.description},
            {"year", g.year}, {"players", g.players}, {"cover", g.cover}, {"crc32", g.crc32}, {"size", g.size}, {"added", g.added}, {"edited", g.edited}};
}

bool parse(const std::string &text, json &out) {
    out = json::parse(text, nullptr, false);
    return !out.is_discarded() && out.is_object();
}

bool load_json(const std::string &path, json &out) {
    std::string t;
    return (read_file(path, t) && parse(t, out)) || (read_file(path + ".bak", t) && parse(t, out));
}

std::string dump(const json &j) { return j.dump(1, ' ', false, json::error_handler_t::replace); }

// A tampered library must not be able to point outside the games directory.
bool safe_relative(const std::string &p) {
    return !p.empty() && p[0] != '/' && p.find(':') == p.npos && p.find('\\') == p.npos && ("/" + p + "/").find("/../") == std::string::npos;
}

}

bool Library::load() {
    json j;
    if (!load_json(paths_.library_file(), j)) return !exists(paths_.library_file());
    std::lock_guard lk(mutex_);
    games_.clear();
    if (j.contains("games") && j["games"].is_array())
        for (auto &e : j["games"]) {
            if (!e.is_object()) continue;
            Game g;
            g.id = get<std::string>(e, "id", ""); g.title = get<std::string>(e, "title", "");
            g.platform = platform_from_key(get<std::string>(e, "platform", ""));
            g.file = get<std::string>(e, "file", ""); g.region_name = get<std::string>(e, "name", "");
            g.genre = get<std::string>(e, "genre", ""); g.developer = get<std::string>(e, "developer", "");
            g.publisher = get<std::string>(e, "publisher", ""); g.description = get<std::string>(e, "description", "");
            g.year = get(e, "year", 0); g.players = get(e, "players", 0);
            g.cover = get<std::string>(e, "cover", ""); g.crc32 = get<uint32_t>(e, "crc32", 0);
            g.size = get<uint64_t>(e, "size", 0); g.added = get<int64_t>(e, "added", 0); g.edited = get(e, "edited", false);
            if (g.id.empty() || g.platform == Platform::Unknown || g.native() || !safe_relative(g.file)) continue;
            if (!g.cover.empty() && !safe_relative(g.cover)) g.cover.clear();
            games_.push_back(std::move(g));
        }
    revision_++;
    return true;
}

bool Library::save_locked() {
    json j{{"version", 1}, {"games", json::array()}};
    for (auto &g : games_) j["games"].push_back(to_json(g));
    return write_file_atomic(paths_.library_file(), dump(j));
}
bool Library::save() { std::lock_guard lk(mutex_); return save_locked(); }
uint64_t Library::revision() const { std::lock_guard lk(mutex_); return revision_; }

void Library::set_native_games(std::vector<Game> g) { std::lock_guard lk(mutex_); native_ = std::move(g); revision_++; }

std::vector<Game> Library::all() const {
    std::lock_guard lk(mutex_);
    auto r = native_;
    r.insert(r.end(), games_.begin(), games_.end());
    return r;
}

std::vector<std::string> Library::genres() const {
    std::vector<std::string> r;
    for (auto &g : all()) if (!g.genre.empty()) r.push_back(g.genre);
    std::sort(r.begin(), r.end());
    r.erase(std::unique(r.begin(), r.end()), r.end());
    return r;
}

std::vector<Game> Library::query(const Query &q, const std::map<std::string, PlayStats> &stats) const {
    auto st = [&](const Game &g) { auto it = stats.find(g.id); return it == stats.end() ? PlayStats{} : it->second; };
    std::vector<Game> r;
    for (auto &g : all()) {
        if (!q.vendor.empty() && q.vendor != info(g.platform).vendor) continue;
        if (q.platform && *q.platform != g.platform) continue;
        if (!q.genre.empty() && q.genre != g.genre) continue;
        if (q.favorites_only && !st(g).favorite) continue;
        if (!iequals_contains(g.title, q.search)) continue;
        r.push_back(g);
    }
    std::stable_sort(r.begin(), r.end(), [&](const Game &a, const Game &b) {
        auto sa = st(a), sb = st(b);
        switch (q.sort) {
            case SortBy::Recent: if (sa.last_played != sb.last_played) return sa.last_played > sb.last_played; break;
            case SortBy::PlayTime: if (sa.seconds != sb.seconds) return sa.seconds > sb.seconds; break;
            case SortBy::Added: if (a.added != b.added) return a.added > b.added; break;
            case SortBy::Title: break;
        }
        return lower(a.title) < lower(b.title);
    });
    return r;
}

std::optional<Game> Library::find(const std::string &id) const {
    for (auto &g : all()) if (g.id == id) return g;
    return {};
}

std::optional<Game> Library::find_duplicate(Platform p, uint32_t crc, uint64_t size) const {
    std::lock_guard lk(mutex_);
    for (auto &g : games_) if (g.platform == p && g.size == size && crc && g.crc32 == crc) return g;
    return {};
}

bool Library::upsert(const Game &g) {
    if (g.native() || !safe_relative(g.file)) return false;
    std::lock_guard lk(mutex_);
    auto it = std::find_if(games_.begin(), games_.end(), [&](auto &x) { return x.id == g.id; });
    if (it == games_.end()) games_.push_back(g); else *it = g;
    revision_++;
    return save_locked();
}

bool Library::remove(const std::string &id) {
    std::lock_guard lk(mutex_);
    auto it = std::find_if(games_.begin(), games_.end(), [&](auto &x) { return x.id == id; });
    if (it == games_.end() || !safe_relative(it->file)) return false;
    // "gba/x.gba" is a single file, "ps1/Set/x.cue" owns its whole directory.
    auto rel = it->file;
    auto first = rel.find('/'), second = first == rel.npos ? rel.npos : rel.find('/', first + 1);
    if (second != rel.npos) rel = rel.substr(0, second);
    auto target = paths_.games() + "/" + rel;
    if (exists(target) && !remove_tree(target)) return false;
    if (!it->cover.empty()) remove_tree(paths_.covers() + "/" + it->cover);
    games_.erase(it);
    revision_++;
    return save_locked();
}

void Profile::load() {
    json j;
    stats_.clear();
    if (!load_json(path_, j) || !j.contains("games") || !j["games"].is_object()) return;
    for (auto &[k, e] : j["games"].items())
        if (e.is_object()) stats_[k] = {get<int64_t>(e, "last", 0), get<uint64_t>(e, "seconds", 0), get<uint32_t>(e, "launches", 0), get(e, "favorite", false)};
}

bool Profile::save() const {
    json j{{"version", 1}, {"games", json::object()}};
    for (auto &[k, s] : stats_)
        if (s.last_played || s.seconds || s.favorite) j["games"][k] = {{"last", s.last_played}, {"seconds", s.seconds}, {"launches", s.launches}, {"favorite", s.favorite}};
    return write_file_atomic(path_, dump(j));
}

bool begin_session(const Paths &p, const Session &s) {
    return write_file_atomic(p.state() + "/session.json", dump({{"game", s.game}, {"profile", s.profile}, {"started", s.started}, {"full", s.full}}));
}

std::optional<Session> take_session(const Paths &p) {
    auto f = p.state() + "/session.json";
    json j;
    if (!load_json(f, j)) return {};
    remove_tree(f);
    remove_tree(f + ".bak");
    Session s{get<std::string>(j, "game", ""), get<std::string>(j, "profile", ""), get<int64_t>(j, "started", 0), get<bool>(j, "full", false)};
    if (s.game.empty()) return {};
    return s;
}

}
