// SPDX-License-Identifier: GPL-2.0-only
#include <vertex/util.hpp>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace vertex {

std::string lower(std::string_view s) {
    std::string r(s);
    for (auto &c : r) if (c >= 'A' && c <= 'Z') c += 32;
    return r;
}

std::string basename(std::string_view p) {
    auto pos = p.find_last_of("/\\");
    return std::string(pos == p.npos ? p : p.substr(pos + 1));
}

std::string extension(std::string_view p) {
    auto b = basename(p);
    auto dot = b.rfind('.');
    return (dot == b.npos || dot == 0) ? "" : lower(b.substr(dot + 1));
}

std::string stem(std::string_view p) {
    auto b = basename(p);
    auto dot = b.rfind('.');
    return (dot == b.npos || dot == 0) ? b : b.substr(0, dot);
}

bool iequals_contains(std::string_view h, std::string_view n) {
    return n.empty() || lower(h).find(lower(n)) != std::string::npos;
}

std::string safe_component(std::string_view in) {
    std::string b = basename(in), out;
    for (unsigned char c : b) {
        if (c < 0x20 || c == 0x7f) continue;
        out += strchr("<>:\"/\\|?*", c) ? '_' : static_cast<char>(c);
    }
    // FAT ignores trailing dots and spaces, which would also hide "..".
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    size_t start = out.find_first_not_of(". ");
    out = start == out.npos ? "" : out.substr(start);
    if (out.size() > 180) {
        auto ext = extension(out);
        size_t keep = 170 - std::min<size_t>(ext.size(), 10);
        while (keep > 0 && (static_cast<unsigned char>(out[keep]) & 0xC0) == 0x80) keep--;
        out = out.substr(0, keep) + (ext.empty() || ext.size() > 10 ? "" : "." + ext);
    }
    return out;
}

std::string display_title(std::string_view name) {
    std::string s = stem(name), out;
    int depth = 0;
    for (char c : s) {
        if (c == '(' || c == '[') depth++;
        else if ((c == ')' || c == ']') && depth > 0) depth--;
        else if (depth == 0) out += c == '_' ? ' ' : c;
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '-')) out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(0, 1);
    // No-Intro order: "Legend of Zelda, The" -> "The Legend of Zelda"
    for (const char *art : {", The", ", A", ", Der", ", Die", ", Das"}) {
        size_t n = strlen(art), p = out.find(art);
        if (p != out.npos && (p + n == out.size() || out.compare(p + n, 3, " - ") == 0)) {
            out = std::string(art + 2) + " " + out.substr(0, p) + out.substr(p + n);
            break;
        }
    }
    return out.empty() ? s : out;
}

bool is_dir(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
bool exists(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0; }
int64_t file_size(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0 ? st.st_size : -1; }

bool make_dirs(const std::string &path) {
    for (size_t i = 1; i <= path.size(); i++)
        if (i == path.size() || path[i] == '/') {
            auto sub = path.substr(0, i);
            if (sub.back() != ':' && !exists(sub)) mkdir(sub.c_str(), 0777);
        }
    return is_dir(path);
}

std::vector<std::string> list_dir(const std::string &path) {
    std::vector<std::string> r;
    if (DIR *d = opendir(path.c_str())) {
        while (auto e = readdir(d)) {
            std::string n = e->d_name;
            if (n != "." && n != "..") r.push_back(n);
        }
        closedir(d);
    }
    std::sort(r.begin(), r.end());
    return r;
}

bool remove_tree(const std::string &path) {
    if (is_dir(path)) {
        for (auto &n : list_dir(path)) remove_tree(path + "/" + n);
        return rmdir(path.c_str()) == 0;
    }
    return unlink(path.c_str()) == 0;
}

bool read_file(const std::string &path, std::string &out, size_t limit) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    out.clear();
    char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        if (out.size() + n > limit) { fclose(f); return false; }
        out.append(buf, n);
    }
    bool ok = !ferror(f);
    fclose(f);
    return ok;
}

bool write_file_atomic(const std::string &path, std::string_view data) {
    std::string tmp = path + ".tmp", bak = path + ".bak";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok) { unlink(tmp.c_str()); return false; }
    // Horizon's rename does not replace existing files, so keep the old version
    // as .bak. Loaders fall back to it if power is lost in between.
    unlink(bak.c_str());
    if (exists(path) && rename(path.c_str(), bak.c_str()) != 0) return false;
    if (rename(tmp.c_str(), path.c_str()) != 0) { rename(bak.c_str(), path.c_str()); return false; }
    return true;
}

static void default_fill(void *p, size_t n) {
    if (FILE *f = fopen("/dev/urandom", "rb")) {
        size_t got = fread(p, 1, n, f);
        fclose(f);
        if (got == n) return;
    }
    abort(); // never fall back to predictable session tokens
}
static void (*g_fill)(void *, size_t) = default_fill;
void set_random_source(void (*fill)(void *, size_t)) { g_fill = fill; }

uint32_t random_u32() { uint32_t v; g_fill(&v, sizeof v); return v; }

std::string random_hex(size_t bytes) {
    std::vector<unsigned char> b(bytes);
    g_fill(b.data(), bytes);
    std::string s;
    for (auto c : b) { s += "0123456789abcdef"[c >> 4]; s += "0123456789abcdef"[c & 15]; }
    return s;
}

std::string format_size(uint64_t b) {
    char buf[32];
    if (b >= (1ull << 30)) snprintf(buf, sizeof buf, "%.1f GB", b / double(1ull << 30));
    else if (b >= (1ull << 20)) snprintf(buf, sizeof buf, "%.1f MB", b / double(1ull << 20));
    else snprintf(buf, sizeof buf, "%.0f KB", b / 1024.0);
    return buf;
}

}
