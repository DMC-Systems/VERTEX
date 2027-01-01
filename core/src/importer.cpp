// SPDX-License-Identifier: GPL-2.0-only
#include <vertex/archive.hpp>
#include <vertex/importer.hpp>
#include <vertex/launch.hpp>
#include <vertex/util.hpp>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <utility>
#include <zlib.h>

namespace vertex {

// --- game database: "VXDB", u32 version, u32 count, then sorted records of
// { u32 key, u32 string offset } followed by the string area. The key is the
// checksum, the string "platform\tname\tgenre\tdeveloper\tyear\tplayers".

static uint32_t rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

bool GameDb::open(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    unsigned char h[12];
    bool ok = fread(h, 1, 12, f) == 12 && !memcmp(h, "VXDB", 4) && rd32(h + 4) == 1;
    fclose(f);
    if (!ok || rd32(h + 8) > 1000000) return false;
    path_ = path;
    count_ = rd32(h + 8);
    strings_ = 12 + uint64_t(count_) * 8;
    return true;
}

bool GameDb::lookup(Platform p, uint32_t crc, DbEntry &out) const {
    if (!count_ || !crc) return false;
    FILE *f = fopen(path_.c_str(), "rb");
    if (!f) return false;
    unsigned char r[8];
    auto rec = [&](size_t i) { return fseek(f, 12 + i * 8, SEEK_SET) == 0 && fread(r, 1, 8, f) == 8; };
    size_t lo = 0, hi = count_;
    while (lo < hi) {
        size_t m = (lo + hi) / 2;
        if (!rec(m)) { fclose(f); return false; }
        if (rd32(r) < crc) lo = m + 1; else hi = m;
    }
    bool found = false;
    const std::string key = info(p).key;
    for (; !found && lo < count_ && rec(lo) && rd32(r) == crc; lo++) {
        char line[512] = {};
        if (fseek(f, strings_ + rd32(r + 4), SEEK_SET) || !fgets(line, sizeof line, f)) break;
        std::vector<std::string> c(1);
        for (char *q = line; *q && *q != '\n'; q++) { if (*q == '\t') c.emplace_back(); else c.back() += *q; }
        c.resize(6);
        if (c[0] != key) continue;
        out = {c[1], c[2], c[3], atoi(c[4].c_str()), atoi(c[5].c_str())};
        found = true;
    }
    fclose(f);
    return found;
}

bool GameDb::lookup_set(Platform p, const std::string &set, DbEntry &out) const {
    auto n = lower(set);
    return lookup(p, uint32_t(::crc32(0, reinterpret_cast<const unsigned char *>(n.data()), uInt(n.size()))), out);
}

bool is_known_bios(const std::string &name) {
    auto n = lower(name);
    for (auto &i : all_platforms()) {
        std::string l = lower(i.bios);
        size_t p = 0;
        while (p < l.size()) {
            auto e = l.find(',', p);
            if (e == l.npos) e = l.size();
            if (l.substr(p, e - p) == n) return true;
            p = e + 1;
        }
    }
    static const char *const extra[] = {"disksys.rom", "gba_bios.bin", "gb_bios.bin", "gbc_bios.bin", "syscard1.pce", "syscard2.pce", "bios_md.bin",
        // arcade boards
        "pgm.zip", "isgsm.zip", "skns.zip", "decocass.zip", "bubsys.zip", "cchip.zip", "midssio.zip", "nmk004.zip", "ym2608.zip", "atarisy1.zip", "konamigx.zip",
        "namcoc69.zip", "namcoc70.zip", "namcoc75.zip", "namcoc76.zip", "systemy2.zip", "coh1000a.zip", "coh1000c.zip", "coh1000t.zip", "coh1000w.zip", "coh1001l.zip",
        "coh1002e.zip", "coh1002m.zip", "coh1002t.zip", "coh1002v.zip", "coh3002c.zip", "coh3002t.zip"};
    for (auto e : extra) if (n == e) return true;
    return false;
}

// A PlayStation 2 BIOS carries a directory of its modules, whatever the file is called.
static bool is_ps2_bios(const std::string &path) {
    auto size = file_size(path);
    if (size != (4 << 20) && size != (8 << 20)) return false;
    std::string d;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    d.resize(1 << 20);
    d.resize(fread(d.data(), 1, d.size(), f));
    fclose(f);
    auto reset = d.find(std::string("RESET\0\0\0\0\0", 10));
    return reset != d.npos && d.compare(reset + 16, 6, "ROMDIR") == 0;
}

// Moves across FAT without replacing anything that is already there.
static bool move_new(const std::string &from, const std::string &to) {
    return !exists(to) && rename(from.c_str(), to.c_str()) == 0;
}

static std::string unique_path(const std::string &dir, const std::string &name) {
    std::string cand = name, ext = extension(name), base = stem(name);
    for (int i = 2; exists(dir + "/" + cand); i++) cand = base + " #" + std::to_string(i) + (ext.empty() ? "" : "." + ext);
    return cand;
}

ImportResult Importer::register_game(Game g, const Identification &id) {
    ImportResult r;
    r.ident = id;
    DbEntry e;
    bool set = info(g.platform).vendor == std::string("Arcade");
    if (set ? db_.lookup_set(g.platform, stem(g.file), e) : db_.lookup(g.platform, g.crc32, e)) {
        g.region_name = e.name;
        g.title = display_title(e.name + ".x");
        g.genre = e.genre; g.developer = e.developer; g.year = e.year; g.players = e.players;
    }
    g.added = time(nullptr);
    char suffix[16];
    snprintf(suffix, sizeof suffix, "%08x", g.crc32 ? g.crc32 : random_u32());
    g.id = std::string(info(g.platform).key) + "-" + suffix;
    if (lib_.find(g.id)) g.id += "-" + random_hex(2);
    if (!lib_.upsert(g)) { r.error = "write_failed"; return r; }
    r.status = ImportStatus::Added;
    r.game_id = g.id;
    if (on_added) on_added(g);
    return r;
}

ImportResult Importer::import_file(const std::string &tmp, const std::string &original, Platform forced) {
    ImportResult r;
    auto name = safe_component(original);
    if (name.empty()) { r.error = "invalid_name"; return r; }
    const auto &paths = lib_.paths();

    if (bool ps2 = is_ps2_bios(tmp); ps2 || is_known_bios(name)) {
        auto to = paths.bios() + "/" + name;
        if (ps2) to = bios_path(paths, info(Platform::PS2), name);
        // Cores expect the documented spelling, e.g. bios_CD_E.bin.
        for (auto &i : all_platforms()) {
            std::string l = i.bios;
            auto p = lower(l).find(lower(name));
            if (!ps2 && p != l.npos) to = bios_path(paths, i, l.substr(p, name.size()));
        }
        make_dirs(to.substr(0, to.rfind('/')));
        if (exists(to)) { r.status = ImportStatus::Duplicate; r.error = "bios_exists"; return r; }
        if (!move_new(tmp, to)) { r.error = "write_failed"; return r; }
        r.status = ImportStatus::BiosAdded;
        return r;
    }

    // Emulators without RetroArch cannot open archives, and a 7z cannot be
    // recognised from outside: store the game itself.
    PackedGame packed;
    if (find_packed_game(tmp, packed, r.error)) {
        constexpr uint64_t reserve = 256ull << 20;
        if (uint64_t space = free_space ? free_space() : UINT64_MAX; packed.size > space || space - packed.size < reserve) { r.error = "no_space"; return r; }
        auto to = tmp + ".game";
        bool big = packed.size > 0xFFFFFFFFull;
        if (exists(to)) remove_tree(to);
        if (big && !(create_big_file && create_big_file(to, packed.size))) { r.error = "file_too_large"; return r; }
        r.error = unpack_game(tmp, packed, to, big, go_on);
        if (r.error.empty()) {
            r = import_file(to, packed.name, forced);
            // Somebody packed this as a game, so ask instead of refusing it.
            if (r.error == "unknown_format") {
                r.error.clear(); r.status = ImportStatus::NeedsPlatform;
                for (auto &i : all_platforms()) if (*i.core && i.vendor != std::string("Arcade")) r.candidates.push_back(i.id);
            }
        }
        if (r.status == ImportStatus::Added) remove_tree(tmp);
        else if (exists(to)) remove_tree(to);
        return r;
    }
    // An arcade set holds no single game, its name tells what it is.
    if (!r.error.empty() && r.error != "no_rom_in_archive") return r;
    auto none = std::exchange(r.error, "");

    auto id = identify(tmp, name);
    // A cartridge in the archive counts more than a file name that an arcade set uses too.
    if (!id.by_content && (extension(name) == "zip" || extension(name) == "7z") && id.error != "unsafe_archive" && id.error != "damaged_archive")
        for (auto p : {Platform::NeoGeo, Platform::Arcade}) if (DbEntry e; db_.lookup_set(p, stem(name), e)) { id = {}; id.platform = p; id.by_content = true; break; }
    if (id.error == "unpack_first" && !none.empty()) id.error = none;
    r.ident = id;
    if (!id.error.empty() && forced == Platform::Unknown) { r.error = id.error; return r; }
    if (id.error == "unsafe_archive" || id.error == "damaged_archive" || id.error == "encrypted_3ds" || id.error == "cia_unsupported") { r.error = id.error; return r; }
    if (id.platform == Platform::Switch) { r.error = "switch_package_unsupported"; return r; }
    // The user may only overrule guesses, not a matching header.
    Platform p = id.by_content ? id.platform : forced != Platform::Unknown ? forced : id.platform;
    if (p == Platform::Unknown) { r.status = ImportStatus::NeedsPlatform; r.candidates = id.candidates; return r; }
    if (p == Platform::Switch) { r.error = "switch_package_unsupported"; return r; }

    uint64_t size = file_size(tmp);
    if (auto dup = lib_.find_duplicate(p, id.crc32, size)) { r.status = ImportStatus::Duplicate; r.game_id = dup->id; return r; }

    auto dir = paths.games() + "/" + info(p).key;
    if (!make_dirs(dir)) { r.error = "write_failed"; return r; }
    if (info(p).vendor == std::string("Arcade")) {
        // The emulator finds a set by its exact file name.
        name = lower(name);
        if (exists(dir + "/" + name)) { r.status = ImportStatus::Duplicate; return r; }
    } else name = unique_path(dir, name);
    if (!move_new(tmp, dir + "/" + name)) { r.error = "write_failed"; return r; }
    Game g;
    g.platform = p;
    g.title = display_title(id.inner_name.empty() ? name : id.inner_name);
    g.region_name = stem(id.inner_name.empty() ? name : id.inner_name);
    g.file = std::string(info(p).key) + "/" + name;
    g.crc32 = id.crc32;
    g.size = size;
    r = register_game(g, id);
    if (r.status != ImportStatus::Added) rename((dir + "/" + name).c_str(), tmp.c_str());
    return r;
}

ImportResult Importer::import_disc_set(const std::string &tmp, const std::string &set_name, Platform forced) {
    ImportResult r;
    auto files = list_dir(tmp);
    std::string sheet;
    for (const char *e : {"m3u", "gdi", "cue"}) for (auto &f : files) if (sheet.empty() && extension(f) == e) sheet = f;
    if (sheet.empty()) { r.error = "no_sheet"; return r; }

    std::vector<std::string> queue{sheet}, tracks;
    for (size_t i = 0; i < queue.size() && i < 64; i++) {
        std::string t;
        auto ext = extension(queue[i]);
        if (ext != "cue" && ext != "m3u" && ext != "gdi") { tracks.push_back(queue[i]); continue; }
        if (!read_file(tmp + "/" + queue[i], t, 1 << 20)) { r.error = "unreadable"; return r; }
        for (auto &ref : sheet_references(t, ext)) {
            // The emulator resolves these names itself, so refuse any that
            // are not plain file names instead of quietly rewriting them.
            if (ref != safe_component(ref)) { r.error = "unsafe_sheet"; return r; }
            if (!exists(tmp + "/" + ref)) r.missing.push_back(ref);
            else queue.push_back(ref);
        }
    }
    if (!r.missing.empty()) { r.status = ImportStatus::Staged; r.error = "missing_files"; return r; }
    if (tracks.empty()) { r.error = "no_sheet"; return r; }

    Identification id;
    uint64_t size = 0;
    for (auto &t : tracks) {
        size += file_size(tmp + "/" + t);
        if (!id.by_content) { auto x = identify(tmp + "/" + t, t, false); if (x.by_content || id.candidates.empty()) id = x; }
    }
    if (!id.by_content && extension(sheet) == "gdi") { id.platform = Platform::Dreamcast; id.by_content = true; }
    r.ident = id;
    Platform p = id.by_content ? id.platform : forced;
    if (p == Platform::Unknown) {
        r.status = ImportStatus::NeedsPlatform;
        r.candidates = {Platform::PS1, Platform::SegaCD, Platform::PCEngineCD, Platform::Saturn};
        return r;
    }
    auto dir = lib_.paths().games() + "/" + info(p).key;
    if (!make_dirs(dir)) { r.error = "write_failed"; return r; }
    auto folder = safe_component(set_name);
    if (folder.empty()) folder = stem(sheet);
    folder = unique_path(dir, folder);
    if (!move_new(tmp, dir + "/" + folder)) { r.error = "write_failed"; return r; }
    Game g;
    g.platform = p;
    g.title = display_title(sheet);
    g.region_name = stem(sheet);
    g.file = std::string(info(p).key) + "/" + folder + "/" + sheet;
    g.size = size;
    r = register_game(g, id);
    if (r.status != ImportStatus::Added) rename((dir + "/" + folder).c_str(), tmp.c_str());
    return r;
}

}
