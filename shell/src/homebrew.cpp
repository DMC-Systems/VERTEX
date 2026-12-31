// SPDX-License-Identifier: GPL-2.0-only
#include "homebrew.hpp"
#include <vertex/util.hpp>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>

namespace vertex {

namespace {
struct Asset { uint32_t magic, version; uint64_t icon_off, icon_size, nacp_off, nacp_size, romfs_off, romfs_size; };
using File = std::unique_ptr<FILE, int (*)(FILE *)>;

bool open_asset(const std::string &path, File &f, uint64_t &base, Asset &a) {
    f.reset(fopen(path.c_str(), "rb"));
    if (!f) return false;
    uint8_t h[0x20];
    uint32_t size;
    if (fread(h, 1, sizeof h, f.get()) != sizeof h || memcmp(h + 0x10, "NRO0", 4)) return false;
    memcpy(&size, h + 0x18, 4);
    base = size;
    return !fseeko(f.get(), off_t(base), SEEK_SET) && fread(&a, 1, sizeof a, f.get()) == sizeof a && !memcmp(&a.magic, "ASET", 4);
}

std::string field(const char *p, size_t n) { std::string s(p, strnlen(p, n)); return s; }
}

bool homebrew_icon(const std::string &nro, std::string &out) {
    File f(nullptr, fclose); uint64_t base; Asset a;
    if (!open_asset(nro, f, base, a) || !a.icon_size || a.icon_size > (4u << 20) || a.icon_off > (1u << 30)) return false;
    out.resize(size_t(a.icon_size));
    return !fseeko(f.get(), off_t(base + a.icon_off), SEEK_SET) && fread(out.data(), 1, out.size(), f.get()) == out.size();
}

std::vector<Homebrew> scan_homebrew(const std::string &dir) {
    std::vector<Homebrew> r;
    auto add = [&](const std::string &p) {
        if (r.size() >= 500) return;
        Homebrew h{p, stem(p), "", ""};
        File f(nullptr, fclose); uint64_t base; Asset a;
        if (open_asset(p, f, base, a) && a.nacp_size >= 0x3070 && a.nacp_off < (1u << 30)) {
            std::vector<char> n(0x4000);
            if (!fseeko(f.get(), off_t(base + a.nacp_off), SEEK_SET) && fread(n.data(), 1, 0x3070, f.get()) == 0x3070) {
                for (size_t i = 0; i < 16; i++) if (auto s = field(&n[i * 0x300], 0x200); !s.empty()) { h.name = s; h.author = field(&n[i * 0x300 + 0x200], 0x100); break; }
                h.version = field(&n[0x3060], 0x10);
            }
        } else if (!f) return;
        r.push_back(std::move(h));
    };
    for (auto &n : list_dir(dir)) {
        auto p = dir + "/" + n;
        if (n.empty() || n[0] == '.') continue;
        if (is_dir(p)) { for (auto &m : list_dir(p)) if (m[0] != '.' && extension(m) == "nro") add(p + "/" + m); }
        else if (extension(n) == "nro") add(p);
    }
    std::sort(r.begin(), r.end(), [](auto &x, auto &y) { return lower(x.name) < lower(y.name); });
    return r;
}

}
