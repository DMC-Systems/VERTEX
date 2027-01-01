// SPDX-License-Identifier: GPL-2.0-only
// Content based ROM identification. Extensions are only used as a hint where
// a format has no header at all, and the result says so (by_content).
#include <vertex/identify.hpp>
#include <vertex/util.hpp>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <zlib.h>

namespace vertex {
namespace {

using Bytes = std::vector<uint8_t>;

uint16_t le16(const uint8_t *p) { return p[0] | p[1] << 8; }
uint32_t le32(const uint8_t *p) { return le16(p) | uint32_t(le16(p + 2)) << 16; }
uint64_t le64(const uint8_t *p) { return le32(p) | uint64_t(le32(p + 4)) << 32; }
uint32_t be32(const uint8_t *p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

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

std::string text(const Bytes &b) {
    std::string s;
    for (auto c : b) { if (!c) break; if (c >= 0x20 && c < 0x7f) s += char(c); }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(0, 1);
    return s;
}

std::string squeeze(std::string s) {
    s.erase(std::unique(s.begin(), s.end(), [](char a, char b) { return a == ' ' && b == ' '; }), s.end());
    return s;
}

uint32_t crc_from(Source &s, uint64_t skip) {
    uint32_t c = ::crc32(0, nullptr, 0);
    Bytes buf(256 * 1024);
    size_t n;
    while ((n = s.read(skip, buf.data(), buf.size())) > 0) { c = ::crc32(c, buf.data(), n); skip += n; }
    return c;
}

void set(Identification &r, Platform p) { r.platform = p; r.by_content = true; }

// --- cartridges -----------------------------------------------------------

bool snes_header(Source &s, uint64_t off, Identification &r) {
    auto h = s.get(off, 0x20);
    if (h.size() < 0x20) return false;
    uint16_t comp = le16(&h[0x1c]), sum = le16(&h[0x1e]);
    if ((comp ^ sum) != 0xffff || (comp == 0xffff && sum == 0) || (comp == 0 && sum == 0xffff)) return false;
    if ((h[0x15] & 0xE0) != 0x20 || h[0x17] > 0x0d) return false;
    set(r, Platform::SNES);
    r.internal_title = text(Bytes(h.begin(), h.begin() + 21));
    return true;
}

// Returns how many leading bytes No-Intro style checksums skip.
uint64_t cartridge(Source &s, const std::string &ext, Identification &r) {
    auto h = s.get(0, 0x200);
    h.resize(0x200);

    if (!memcmp(h.data(), "NES\x1a", 4)) { set(r, Platform::NES); return 16; }
    if (!memcmp(h.data(), "FDS\x1a", 4)) { set(r, Platform::NES); return 16; }
    if (!memcmp(h.data(), "\x01*NINTENDO-HVC*", 15) || !memcmp(h.data(), "UNIF", 4)) { set(r, Platform::NES); return 0; }

    switch (be32(h.data())) {
        case 0x80371240: set(r, Platform::N64); r.internal_title = squeeze(text(Bytes(&h[0x20], &h[0x34]))); return 0;
        case 0x37804012: case 0x40123780: set(r, Platform::N64); return 0;
    }

    if (be32(&h[0x104]) == 0xCEED6666) {
        uint8_t x = 0;
        for (int i = 0x134; i <= 0x14c; i++) x = x - h[i] - 1;
        if (x == h[0x14d]) {
            set(r, h[0x143] & 0x80 ? Platform::GBC : Platform::GB);
            r.internal_title = text(Bytes(&h[0x134], &h[h[0x143] & 0x80 ? 0x13f : 0x143]));
            return 0;
        }
    }
    if (be32(&h[4]) == 0x24FFAE51 && h[0xb2] == 0x96) {
        uint8_t x = 0;
        for (int i = 0xa0; i < 0xbd; i++) x -= h[i];
        if (uint8_t(x - 0x19) == h[0xbd]) {
            set(r, Platform::GBA);
            r.internal_title = text(Bytes(&h[0xa0], &h[0xac]));
            r.serial = text(Bytes(&h[0xac], &h[0xb0]));
            return 0;
        }
    }
    if (be32(&h[0xc0]) == 0x24FFAE51 && le16(&h[0x15c]) == 0xCF56) {
        set(r, Platform::NDS);
        r.internal_title = text(Bytes(&h[0], &h[12]));
        r.serial = text(Bytes(&h[12], &h[16]));
        return 0;
    }
    if (!memcmp(&h[0x100], "NCSD", 4) || !memcmp(&h[0x100], "NCCH", 4)) { set(r, Platform::N3DS); return 0; }
    if (le32(h.data()) == 0x2020 && le16(&h[4]) == 0 && ext == "cia") { r.error = "cia_unsupported"; return 0; }

    if (!memcmp(&h[0x100], "SEGA", 4) || !memcmp(&h[0x101], "SEGA", 4)) {
        bool x32 = !memcmp(&h[0x100], "SEGA 32X", 8);
        set(r, x32 ? Platform::Sega32X : Platform::MegaDrive);
        auto t = text(Bytes(&h[0x150], &h[0x180]));
        r.internal_title = squeeze(t.empty() ? text(Bytes(&h[0x120], &h[0x150])) : t);
        r.serial = text(Bytes(&h[0x180], &h[0x18e]));
        return 0;
    }
    // Interleaved Super Magic Drive dump: 512 byte header, odd bytes first.
    if (s.size > 512 + 16384 && s.size % 16384 == 512 && h[8] == 0xAA && h[9] == 0xBB) {
        auto b = s.get(512, 16384);
        if (b.size() == 16384 && b[0x2000 + 0x80] == 'S' && b[0x80] == 'E' && b[0x2000 + 0x81] == 'G') { set(r, Platform::MegaDrive); return 0; }
    }
    for (uint64_t off : {0x7ff0, 0x3ff0, 0x1ff0}) {
        auto t = s.get(off, 16);
        if (t.size() == 16 && !memcmp(t.data(), "TMR SEGA", 8)) {
            int region = t[15] >> 4;
            set(r, region >= 5 && region <= 7 ? Platform::GameGear : Platform::MasterSystem);
            if (ext == "gg") r.platform = Platform::GameGear;   // several GG titles carry an SMS region
            return 0;
        }
    }
    if (s.size >= 0x8000 && s.size <= (12u << 20) + 512) {
        uint64_t skip = s.size % 1024 == 512 ? 512 : 0;
        for (uint64_t off : {0x7fc0, 0xffc0, 0x40ffc0}) if (snes_header(s, skip + off, r)) return skip;
    }
    return 0;
}

// --- discs ----------------------------------------------------------------

struct Disc { Source &s; uint64_t base; uint32_t stride; // user data offset and sector size
    Bytes sector(uint32_t lba, size_t n = 2048) { return s.get(base + uint64_t(lba) * stride, n); } };

std::string iso_boot_file(Disc d, const Bytes &pvd) {
    uint32_t lba = le32(&pvd[156 + 2]);
    auto dir = d.sector(lba);
    for (size_t p = 0; p + 34 < dir.size() && dir[p];) {
        size_t len = dir[p], nlen = dir[p + 32];
        if (p + 33 + nlen > dir.size()) break;
        if (nlen >= 10 && !memcmp(&dir[p + 33], "SYSTEM.CNF", 10)) return text(d.sector(le32(&dir[p + 2]), 128));
        p += len;
    }
    return "";
}

bool disc(Source &s, Identification &r) {
    static const uint8_t sync[12] = {0,255,255,255,255,255,255,255,255,255,255,0};
    auto gc = s.get(0, 0x60);
    if (gc.size() == 0x60) {
        if (be32(&gc[0x1c]) == 0xC2339F3D) { set(r, Platform::GameCube); r.serial = text(Bytes(&gc[0], &gc[6])); r.internal_title = text(Bytes(&gc[0x20], &gc[0x60])); return true; }
        if (be32(&gc[0x18]) == 0x5D1C9EA3) { set(r, Platform::Wii); r.serial = text(Bytes(&gc[0], &gc[6])); r.internal_title = text(Bytes(&gc[0x20], &gc[0x60])); return true; }
    }
    uint64_t base = 0; uint32_t stride = 2048;
    if (s.is(0, sync, 12)) { auto m = s.get(15, 1); base = !m.empty() && m[0] == 2 ? 24 : 16; stride = 2352; }
    Disc d{s, base, stride};
    // Raw track dumps may include the 150 sector pregap.
    for (uint32_t lead : {0u, 150u}) {
        auto ip = d.sector(lead, 256);
        if (ip.size() < 256) continue;
        if (!memcmp(ip.data(), "SEGADISCSYSTEM", 14) || !memcmp(ip.data(), "SEGABOOTDISC", 12)) { set(r, Platform::SegaCD); return true; }
        if (!memcmp(ip.data(), "SEGA SEGASATURN", 15)) { set(r, Platform::Saturn); r.internal_title = squeeze(text(Bytes(&ip[0x60], &ip[0xd0]))); return true; }
        if (!memcmp(ip.data(), "SEGA SEGAKATANA", 15)) { set(r, Platform::Dreamcast); r.internal_title = squeeze(text(Bytes(&ip[0x80], &ip[0x100]))); return true; }
    }
    for (uint32_t lead : {0u, 1u, 150u, 151u, 225u}) {
        auto b = d.sector(lead, 0x40);
        if (b.size() == 0x40 && !memcmp(&b[0x20], "PC Engine CD-ROM SYSTEM", 23)) { set(r, Platform::PCEngineCD); return true; }
    }
    auto pvd = d.sector(16);
    if (pvd.size() == 2048 && !memcmp(&pvd[1], "CD001", 5)) {
        auto sys = text(Bytes(&pvd[8], &pvd[40]));
        if (sys == "PSP GAME") { set(r, Platform::PSP); return true; }
        auto cnf = iso_boot_file(d, pvd);
        if (cnf.find("BOOT2") != cnf.npos) set(r, Platform::PS2);
        else if (cnf.find("BOOT") != cnf.npos || sys == "PLAYSTATION") set(r, Platform::PS1);
        else return false;
        auto p = cnf.find(":");
        for (; p != cnf.npos && p < cnf.size() && (cnf[p] == ':' || cnf[p] == '\\' || cnf[p] == '/');) p++;
        if (p != cnf.npos && cnf.size() >= p + 11) r.serial = cnf.substr(p, 11);
        return true;
    }
    return false;
}

bool cso(Source &s, Identification &r) {
    auto h = s.get(0, 24);
    if (h.size() < 24 || memcmp(h.data(), "CISO", 4)) return false;
    uint64_t total = le64(&h[8]); uint32_t block = le32(&h[16]); unsigned align = h[21];
    if (block < 2048 || block > 65536 || total == 0 || align > 16) return false;
    auto idx = s.get(24 + (16 * 2048 / block) * 4, 8);
    if (idx.size() < 8) return false;
    uint64_t a = uint64_t(le32(&idx[0]) & 0x7fffffff) << align, b = uint64_t(le32(&idx[4]) & 0x7fffffff) << align;
    if (b <= a || b - a > block + 4096) return false;
    auto in = s.get(a, b - a); Bytes out(block);
    if (le32(&idx[0]) >> 31) out = in; else {
        z_stream z{}; if (inflateInit2(&z, -15) != Z_OK) return false;
        z.next_in = in.data(); z.avail_in = in.size(); z.next_out = out.data(); z.avail_out = out.size();
        inflate(&z, Z_FINISH); out.resize(z.total_out); inflateEnd(&z);
    }
    size_t o = (16 * 2048) % block;
    if (out.size() < o + 40) return false;
    auto sys = text(Bytes(&out[o + 8], &out[o + 40]));
    if (sys == "PSP GAME") { set(r, Platform::PSP); return true; }
    if (sys == "PLAYSTATION") { set(r, Platform::PS2); return true; }
    return false;
}

bool pbp(Source &s, Identification &r) {
    auto h = s.get(0, 0x28);
    if (h.size() < 0x28 || memcmp(h.data(), "\0PBP", 4)) return false;
    uint32_t a = le32(&h[8]), b = le32(&h[12]);
    if (b <= a || b - a > 65536) return false;
    auto f = s.get(a, b - a);
    if (f.size() < 20 || memcmp(f.data(), "\0PSF", 4)) return false;
    uint32_t keys = le32(&f[8]), vals = le32(&f[12]), n = le32(&f[16]);
    r.platform = Platform::PSP; r.by_content = true;
    for (uint32_t i = 0; i < n && 20 + (i + 1) * 16 <= f.size(); i++) {
        const uint8_t *e = &f[20 + i * 16];
        uint64_t k = uint64_t(keys) + le16(e), v = uint64_t(vals) + le32(e + 12);
        if (k >= f.size() || v >= f.size()) break;
        auto key = text(Bytes(f.begin() + k, f.end())), val = text(Bytes(f.begin() + v, f.end()));
        if (key == "CATEGORY" && val == "ME") r.platform = Platform::PS1;
        if (key == "TITLE") r.internal_title = val;
        if (key == "DISC_ID") r.serial = val;
    }
    return true;
}

// --- Switch packages: recognised, never decrypted --------------------------

bool switch_package(Source &s, Identification &r) {
    if (s.is(0x100, "HEAD") && s.size > 0x200) { set(r, Platform::Switch); r.switch_content = SwitchContent::Unspecified; return true; }
    auto h = s.get(0, 16);
    if (h.size() < 16 || memcmp(h.data(), "PFS0", 4)) return false;
    uint32_t files = le32(&h[4]), strs = le32(&h[8]);
    if (files == 0 || files > 4096 || strs > (1u << 20)) return false;
    set(r, Platform::Switch);
    r.switch_content = SwitchContent::Unspecified;
    auto names = s.get(16 + uint64_t(files) * 24, strs);
    for (size_t p = 0; p < names.size();) {
        auto n = text(Bytes(names.begin() + p, names.end()));
        // "<rights id>.tik": the first 16 digits are the title id.
        if (n.size() == 36 && extension(n) == "tik") {
            r.serial = n.substr(0, 16);
            auto low = strtoul(n.substr(13, 3).c_str(), nullptr, 16);
            r.switch_content = low == 0 ? SwitchContent::Base : low == 0x800 ? SwitchContent::Update : SwitchContent::AddOn;
        }
        while (p < names.size() && names[p]) p++;
        p++;
    }
    return true;
}

// --- archives ---------------------------------------------------------------

struct ZipEntry { std::string name; uint64_t csize, usize, offset; uint32_t crc; uint16_t method; };

bool zip_entries(Source &s, std::vector<ZipEntry> &out, std::string &err) {
    size_t tail = std::min<uint64_t>(s.size, 65557);
    auto b = s.get(s.size - tail, tail);
    size_t p = b.size() < 22 ? 0 : b.size() - 22 + 1;
    while (p > 0 && le32(&b[p - 1]) != 0x06054b50) p--;
    if (p == 0) { err = "damaged_archive"; return false; }
    p--;
    uint32_t n = le16(&b[p + 10]), size = le32(&b[p + 12]), off = le32(&b[p + 16]);
    if (n == 0xffff || off == 0xffffffff || size > (4u << 20)) { err = "unsupported_archive"; return false; }
    auto cd = s.get(off, size);
    size_t q = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (q + 46 > cd.size() || le32(&cd[q]) != 0x02014b50) { err = "damaged_archive"; return false; }
        size_t nl = le16(&cd[q + 28]), xl = le16(&cd[q + 30]), cl = le16(&cd[q + 32]);
        if (q + 46 + nl + xl + cl > cd.size()) { err = "damaged_archive"; return false; }
        ZipEntry e{std::string(reinterpret_cast<char *>(&cd[q + 46]), nl), le32(&cd[q + 20]), le32(&cd[q + 24]), le32(&cd[q + 42]), le32(&cd[q + 16]), le16(&cd[q + 10])};
        q += 46 + nl + xl + cl;
        // Names that could escape a target directory make the archive unacceptable.
        std::string norm = e.name; std::replace(norm.begin(), norm.end(), '\\', '/');
        if (norm.empty() || norm[0] == '/' || norm.find(':') != norm.npos || ("/" + norm + "/").find("/../") != std::string::npos || norm.find('\0') != norm.npos) { err = "unsafe_archive"; return false; }
        if (norm.back() == '/') continue;
        // Deflate tops out near 1032:1, anything beyond is forged.
        if (e.usize > (1ull << 20) && e.usize / 1100 > e.csize) { err = "unsafe_archive"; return false; }
        out.push_back(e);
    }
    return true;
}

// Unpacks a member piece by piece and checks its checksum. Only the first
// `keep` bytes stay in memory: a console menu has no room for a whole DS game.
bool zip_head(Source &s, const ZipEntry &e, size_t keep, Bytes &out) {
    auto h = s.get(e.offset, 30);
    if (h.size() < 30 || le32(h.data()) != 0x04034b50 || (e.method != 0 && e.method != 8)) return false;
    uint64_t pos = e.offset + 30 + le16(&h[26]) + le16(&h[28]), left = e.csize, total = 0;
    uint32_t crc = ::crc32(0, nullptr, 0);
    Bytes in(64 * 1024), buf(64 * 1024);
    auto take = [&](const uint8_t *p, size_t n) {
        crc = ::crc32(crc, p, uInt(n)); total += n;
        if (out.size() < keep) out.insert(out.end(), p, p + std::min(n, keep - out.size()));
        return total <= e.usize;
    };
    out.reserve(size_t(std::min<uint64_t>(keep, e.usize)));
    z_stream z{};
    if (e.method == 8 && inflateInit2(&z, -15) != Z_OK) return false;
    int rc = e.method == 8 ? Z_OK : Z_STREAM_END;
    bool ok = true;
    while (ok && left && (e.method == 0 || rc == Z_OK)) {
        size_t n = s.read(pos, in.data(), size_t(std::min<uint64_t>(in.size(), left)));
        if (!n) { ok = false; break; }
        pos += n; left -= n;
        if (e.method == 0) { ok = take(in.data(), n); continue; }
        z.next_in = in.data(); z.avail_in = uInt(n);
        do {
            z.next_out = buf.data(); z.avail_out = uInt(buf.size());
            rc = inflate(&z, Z_NO_FLUSH);
            if (rc != Z_OK && rc != Z_STREAM_END && rc != Z_BUF_ERROR) { ok = false; break; }
            ok = take(buf.data(), buf.size() - z.avail_out);
            if (rc == Z_BUF_ERROR) { rc = Z_OK; break; }        // wants more input
        } while (ok && rc == Z_OK && (z.avail_in || !z.avail_out));
    }
    if (e.method == 8) inflateEnd(&z);
    return ok && rc == Z_STREAM_END && total == e.usize && crc == e.crc;
}

const char *const kCartExt = " nes fds unf unif sfc smc swc fig n64 z64 v64 gb gbc gba nds sms gg md gen smd 32x bin a26 pce ";
bool in_list(const char *list, const std::string &e) { return !e.empty() && strstr(list, (" " + e + " ").c_str()); }

void by_extension(const std::string &ext, uint64_t size, Identification &r) {
    // Formats without a header. .bin stays undecided on purpose.
    if (ext == "a26" && size <= 65536 && size >= 1024) r.platform = Platform::Atari2600;
    else if (ext == "pce" && size <= (3u << 20) && size >= 8192) r.platform = Platform::PCEngine;
    else if (ext == "sms" && size <= (4u << 20)) r.platform = Platform::MasterSystem;
    else if (ext == "gg" && size <= (4u << 20)) r.platform = Platform::GameGear;
    else if ((ext == "sfc" || ext == "smc") && size >= 0x8000 && size <= (12u << 20)) r.platform = Platform::SNES;
    else if ((ext == "md" || ext == "gen") && size >= 512 && size <= (16u << 20)) r.platform = Platform::MegaDrive;
    else if (ext == "cdi" && size > (1u << 20)) r.platform = Platform::Dreamcast;
    else if (ext == "bin") {
        if (size <= 65536) r.candidates = {Platform::Atari2600, Platform::MegaDrive};
        else if (size <= (16u << 20)) r.candidates = {Platform::MegaDrive, Platform::MasterSystem};
        else r.candidates = {Platform::PS1, Platform::SegaCD, Platform::Saturn, Platform::PCEngineCD};
    } else if (ext == "iso" || ext == "img" || ext == "chd")
        r.candidates = {Platform::PS1, Platform::SegaCD, Platform::PCEngineCD, Platform::Saturn, Platform::Dreamcast, Platform::PS2, Platform::PSP};
}

void raw(Source &s, const std::string &ext, bool hash, Identification &r) {
    if (switch_package(s, r)) return;
    if (pbp(s, r) || cso(s, r)) return;
    if (s.is(0, "WBFS")) { set(r, Platform::Wii); auto t = s.get(0x200, 6); r.serial = text(t); return; }
    if (s.is(0, "RVZ\x01", 4) || s.is(0, "WIA\x01", 4)) {
        auto t = s.get(0x48, 4);
        if (t.size() == 4 && be32(t.data()) == 1) set(r, Platform::GameCube);
        else if (t.size() == 4 && be32(t.data()) == 2) set(r, Platform::Wii);
        else r.candidates = {Platform::GameCube, Platform::Wii};
        return;
    }
    if (s.is(0, "WUX0")) { set(r, Platform::WiiU); return; }
    if (ext == "wud" && s.is(0, "WUP-")) { set(r, Platform::WiiU); auto t = s.get(0, 10); r.serial = text(t); return; }
    if (s.size > 144 && s.is(s.size - 4, "\x16\x9f\x52\xd6", 4)) { set(r, Platform::WiiU); return; }   // ZArchive footer (.wua)
    if (s.is(0, "\x01\xc0\x0b\xb1", 4)) { auto t = s.get(4, 4); set(r, t.size() == 4 && le32(t.data()) == 1 ? Platform::Wii : Platform::GameCube); return; }   // GCZ
    if (s.is(0, "MComprHD")) { by_extension("chd", s.size, r); return; }
    if (disc(s, r)) return;
    uint64_t skip = cartridge(s, ext, r);
    if (r.platform == Platform::Unknown) by_extension(ext, s.size, r);
    if (hash && s.size <= (128u << 20) && r.platform != Platform::Unknown) r.crc32 = crc_from(s, skip);
}

}

std::vector<std::string> sheet_references(const std::string &t, const std::string &ext) {
    std::vector<std::string> out;
    size_t p = 0;
    if (t.compare(0, 3, "\xEF\xBB\xBF") == 0) p = 3;
    bool first = true;
    while (p < t.size()) {
        size_t e = t.find_first_of("\r\n", p);
        if (e == t.npos) e = t.size();
        auto line = t.substr(p, e - p);
        p = e + 1;
        size_t a = line.find_first_not_of(" \t");
        if (a == line.npos) continue;
        line = line.substr(a);
        if (ext == "m3u") { if (line[0] != '#') out.push_back(line); }
        else if (ext == "gdi" && first) { first = false; }
        else if (ext == "gdi" || lower(line.substr(0, 5)) == "file ") {
            size_t q = line.find('"'), z = line.rfind('"');
            if (q != line.npos && z > q) out.push_back(line.substr(q + 1, z - q - 1));
            else {
                std::vector<std::string> w; size_t i = 0;
                while (i < line.size()) { size_t j = line.find(' ', i); if (j == line.npos) j = line.size(); if (j > i) w.push_back(line.substr(i, j - i)); i = j + 1; }
                size_t k = ext == "gdi" ? 4 : 1;
                if (w.size() > k) out.push_back(w[k]);
            }
        }
    }
    return out;
}

Identification identify(const std::string &path, const std::string &name, bool hash) {
    Identification r;
    FileSource s(path);
    if (!s.f) { r.error = "unreadable"; return r; }
    if (s.size == 0) { r.error = "empty_file"; return r; }
    auto ext = extension(name);

    if (s.is(0, "7z\xBC\xAF\x27\x1C", 6)) {
        // No unpacker in the core library: let the user name the platform.
        for (auto &i : all_platforms()) if (i.support == Support::CoreBuilt && i.vendor != std::string("Arcade") && strstr(i.extensions, "cue") == nullptr) r.candidates.push_back(i.id);
        return r;
    }
    if (s.is(0, "PK\x03\x04", 4)) {
        std::vector<ZipEntry> es;
        if (!zip_entries(s, es, r.error)) return r;
        std::vector<ZipEntry> roms;
        for (auto &e : es) if (in_list(kCartExt, extension(e.name))) roms.push_back(e);
        if (roms.size() == 1) {
            Bytes data;
            // Every header lies in the first 16 MiB. Formats whose checksum skips
            // a header are smaller than that, larger ones use the one in the archive.
            constexpr size_t kHead = 16u << 20;
            if (!zip_head(s, roms[0], kHead, data)) { r.error = "damaged_archive"; return r; }
            bool whole = roms[0].usize <= kHead;
            MemSource m(std::move(data), roms[0].usize);
            raw(m, extension(roms[0].name), hash && whole, r);
            if (hash && !whole && r.platform != Platform::Unknown) r.crc32 = roms[0].crc;
            r.inner_name = basename(roms[0].name);
            return r;
        }
        // Arcade sets hold many chip dumps with free-form extensions.
        // The board is part of the set: Neo Geo sets name their chips nnn-p1.p1, nnn-c1.c1 and so on.
        if (roms.empty() && es.size() >= 2) {
            bool p = false, c = false;
            for (auto &e : es) { auto x = extension(e.name); p |= x == "p1" || x == "ep1" || x == "pg1"; c |= x == "c1"; }
            r.platform = p && c ? Platform::NeoGeo : Platform::Arcade;
        }
        else r.error = roms.empty() ? "no_rom_in_archive" : "multiple_roms_in_archive";
        return r;
    }
    raw(s, ext, hash, r);
    if (!r.ok() && !r.ambiguous() && r.error.empty()) r.error = "unknown_format";
    return r;
}

}
