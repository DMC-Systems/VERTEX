// SPDX-License-Identifier: GPL-2.0-only
// Internal: random access to a file and reading of ZIP archives.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace vertex {

using Bytes = std::vector<uint8_t>;

inline uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }
inline uint32_t le32(const uint8_t *p) { return le16(p) | uint32_t(le16(p + 2)) << 16; }
inline uint64_t le64(const uint8_t *p) { return le32(p) | uint64_t(le32(p + 4)) << 32; }
inline uint32_t be32(const uint8_t *p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

struct Source {
    uint64_t size = 0;
    virtual ~Source() = default;
    virtual size_t read(uint64_t off, void *out, size_t n) = 0;
    Bytes get(uint64_t off, size_t n) { Bytes b(n); b.resize(read(off, b.data(), n)); return b; }
    bool is(uint64_t off, const void *magic, size_t n) { auto b = get(off, n); return b.size() == n && !memcmp(b.data(), magic, n); }
    bool is(uint64_t off, const char *s) { return is(off, s, strlen(s)); }
};

struct FileSource : Source {
    FILE *f;
    explicit FileSource(const std::string &p) : f(fopen(p.c_str(), "rb")) {
        if (f) { fseeko(f, 0, SEEK_END); size = ftello(f); }
    }
    ~FileSource() override { if (f) fclose(f); }
    size_t read(uint64_t off, void *out, size_t n) override {
        if (!f || off >= size || fseeko(f, off, SEEK_SET)) return 0;
        return fread(out, 1, n, f);
    }
};

struct MemSource : Source {
    Bytes d;        // may hold only the beginning of `size` bytes
    explicit MemSource(Bytes b, uint64_t full) : d(std::move(b)) { size = full; }
    size_t read(uint64_t off, void *out, size_t n) override {
        if (off >= d.size()) return 0;
        n = std::min<uint64_t>(n, d.size() - off);
        memcpy(out, d.data() + off, n);
        return n;
    }
};

struct ZipEntry { std::string name; uint64_t csize, usize, offset; uint32_t crc; uint16_t method; };
using Sink = std::function<bool(const uint8_t *, size_t)>;     // false stops

bool zip_entries(Source &s, std::vector<ZipEntry> &out, std::string &err);
// Unpacks a member piece by piece and checks its checksum.
bool zip_stream(Source &s, const ZipEntry &e, const Sink &sink);

// Files that hold one cartridge game.
inline bool in_list(const char *list, const std::string &e) { return !e.empty() && strstr(list, (" " + e + " ").c_str()); }
constexpr char kCartExt[] = " nes fds unf unif sfc smc swc fig n64 z64 v64 gb gbc gba nds sms gg md gen smd 32x bin a26 pce ";

}
