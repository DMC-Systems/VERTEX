// SPDX-License-Identifier: GPL-2.0-only
// Reading of ZIP and 7z archives on a console with little memory.
#include <vertex/archive.hpp>
#include <vertex/util.hpp>
#include "source.hpp"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <new>
#include <zlib.h>
extern "C" {
#include "../../third_party/lzma/7z.h"
#include "../../third_party/lzma/7zCrc.h"
#include "../../third_party/lzma/Lzma2Dec.h"
#include "../../third_party/lzma/LzmaDec.h"
}

namespace vertex {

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
        if (e.csize == 0xffffffff || e.usize == 0xffffffff || e.offset == 0xffffffff) { err = "unsupported_archive"; return false; }
        // Deflate tops out near 1032:1, anything beyond is forged.
        if (e.usize > (1ull << 20) && e.usize / 1100 > e.csize) { err = "unsafe_archive"; return false; }
        out.push_back(e);
    }
    return true;
}

bool zip_stream(Source &s, const ZipEntry &e, const Sink &sink) {
    auto h = s.get(e.offset, 30);
    if (h.size() < 30 || le32(h.data()) != 0x04034b50 || (e.method != 0 && e.method != 8)) return false;
    uint64_t pos = e.offset + 30 + le16(&h[26]) + le16(&h[28]), left = e.csize, total = 0;
    uint32_t crc = ::crc32(0, nullptr, 0);
    Bytes in(64 * 1024), buf(64 * 1024);
    auto take = [&](const uint8_t *p, size_t n) {
        crc = ::crc32(crc, p, uInt(n)); total += n;
        return total <= e.usize && (!n || sink(p, n));
    };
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

namespace {

// --- 7z -------------------------------------------------------------------

constexpr size_t kMaxBlock = 128u << 20, kSpare = 24u << 20;

// Large blocks are only taken if the menu keeps room for its pictures.
void *sz_alloc(ISzAllocPtr, size_t n) {
    if (!n || n > kMaxBlock) return nullptr;
    void *p = malloc(n);
    if (p && n > (1u << 20)) { void *q = malloc(kSpare); if (!q) { free(p); return nullptr; } free(q); }
    return p;
}
void sz_free(ISzAllocPtr, void *p) { free(p); }
const ISzAlloc kAlloc = {sz_alloc, sz_free};

struct FileStream { ISeekInStream vt; FILE *f; };      // vt first: the SDK passes its address back
SRes stream_read(ISeekInStreamPtr p, void *buf, size_t *size) {
    auto *f = reinterpret_cast<const FileStream *>(p)->f;
    size_t want = *size;
    *size = fread(buf, 1, want, f);
    return *size < want && ferror(f) ? SZ_ERROR_READ : SZ_OK;
}
SRes stream_seek(ISeekInStreamPtr p, Int64 *pos, ESzSeek origin) {
    auto *f = reinterpret_cast<const FileStream *>(p)->f;
    if (fseeko(f, *pos, origin == SZ_SEEK_SET ? SEEK_SET : origin == SZ_SEEK_CUR ? SEEK_CUR : SEEK_END)) return SZ_ERROR_READ;
    *pos = ftello(f);
    return SZ_OK;
}

struct SevenZip {
    FileStream file{};
    CLookToRead2 look{};
    CSzArEx db{};
    std::unique_ptr<Byte[]> buf;
    SRes rc = SZ_ERROR_READ;

    explicit SevenZip(const std::string &path) : buf(new Byte[1 << 16]) {
        static const bool table = (CrcGenerateTable(), true);
        (void)table;
        SzArEx_Init(&db);
        file.f = fopen(path.c_str(), "rb");
        if (!file.f) return;
        file.vt.Read = stream_read; file.vt.Seek = stream_seek;
        LookToRead2_CreateVTable(&look, False);
        look.realStream = &file.vt; look.buf = buf.get(); look.bufSize = 1 << 16;
        LookToRead2_INIT(&look)
        rc = SzArEx_Open(&db, &look.vt, &kAlloc, &kAlloc);
    }
    ~SevenZip() { SzArEx_Free(&db, &kAlloc); if (file.f) fclose(file.f); }
    SevenZip(const SevenZip &) = delete;

    std::string name(uint32_t i) const {
        size_t n = SzArEx_GetFileNameUtf16(&db, i, nullptr);
        if (n < 2 || n > 4096) return "";
        std::vector<UInt16> u(n);
        SzArEx_GetFileNameUtf16(&db, i, u.data());
        std::string s;
        for (size_t k = 0; k + 1 < n; k++) {
            uint32_t c = u[k];
            if (c >= 0xd800 && c < 0xdc00 && k + 2 < n && (u[k + 1] & 0xfc00) == 0xdc00) c = 0x10000 + ((c - 0xd800) << 10) + (u[++k] - 0xdc00);
            if (c < 0x80) s += char(c);
            else if (c < 0x800) { s += char(0xc0 | c >> 6); s += char(0x80 | (c & 63)); }
            else if (c < 0x10000) { s += char(0xe0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
            else { s += char(0xf0 | c >> 18); s += char(0x80 | (c >> 12 & 63)); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
        }
        std::replace(s.begin(), s.end(), '\\', '/');
        return s;
    }
};

std::string sz_error(SRes rc) { return rc == SZ_ERROR_MEM ? "out_of_memory" : rc == SZ_ERROR_UNSUPPORTED ? "unpack_first" : "damaged_archive"; }

// The SDK unpacks a whole solid block into memory. Games are far larger than
// that, so the two usual methods are decoded here with only their dictionary.
std::string seven_stream(SevenZip &z, uint32_t index, const Sink &sink) {
    auto &db = z.db;
    uint32_t fo = db.FileToFolder[index];
    if (fo == UInt32(-1) || fo >= db.db.NumFolders) return "damaged_archive";
    const Byte *data = db.db.CodersData + db.db.FoCodersOffsets[fo];
    CSzData sd{data, db.db.FoCodersOffsets[fo + 1] - db.db.FoCodersOffsets[fo]};
    CSzFolder folder;
    if (auto rc = SzGetNextFolderItem(&folder, &sd); rc != SZ_OK) return sz_error(rc);
    if (folder.NumCoders != 1 || folder.NumPackStreams != 1) return "unpack_first";
    const auto &co = folder.Coders[0];
    Byte props[LZMA_PROPS_SIZE] = {};
    enum { Copy = 0, Lzma2 = 0x21, Lzma = 0x30101 };
    if (co.MethodID != Copy && co.MethodID != Lzma2 && co.MethodID != Lzma) return "unpack_first";
    if (co.PropsSize != (co.MethodID == Lzma ? LZMA_PROPS_SIZE : co.MethodID == Lzma2 ? 1 : co.PropsSize)) return "damaged_archive";
    if (co.MethodID != Copy) memcpy(props, data + co.PropsOffset, co.PropsSize);

    uint64_t skip = db.UnpackPositions[index] - db.UnpackPositions[db.FolderToFile[fo]], size = SzArEx_GetFileSize(&db, index), total = skip + size;
    const auto *pp = db.db.PackPositions + db.db.FoStartPackStreamIndex[fo];
    uint64_t pos = db.dataPos + pp[0], pack = pp[1] - pp[0];
    if (fseeko(z.file.f, off_t(pos), SEEK_SET)) return "damaged_archive";

    // A dictionary larger than the data has no use but may not fit in memory.
    struct Dec { CLzmaDec a; CLzma2Dec b; Dec() { LzmaDec_CONSTRUCT(&a); Lzma2Dec_CONSTRUCT(&b); } ~Dec() { LzmaDec_Free(&a, &kAlloc); Lzma2Dec_Free(&b, &kAlloc); } } d;
    if (co.MethodID == Lzma) {
        uint32_t dic = le32(props + 1), use = uint32_t(std::min<uint64_t>(dic, std::max<uint64_t>(total, 4096)));
        for (int i = 0; i < 4; i++) props[1 + i] = Byte(use >> (8 * i));
        if (auto rc = LzmaDec_Allocate(&d.a, props, LZMA_PROPS_SIZE, &kAlloc); rc != SZ_OK) return sz_error(rc);
        LzmaDec_Init(&d.a);
    } else if (co.MethodID == Lzma2) {
        for (Byte p = 0; p < props[0]; p++) if ((uint64_t(2 | (p & 1)) << (p / 2 + 11)) >= total) { props[0] = p; break; }
        if (auto rc = Lzma2Dec_Allocate(&d.b, props[0], &kAlloc); rc != SZ_OK) return sz_error(rc);
        Lzma2Dec_Init(&d.b);
    }

    std::unique_ptr<Byte[]> in(new Byte[1 << 16]), out(new Byte[1 << 16]);
    size_t have = 0, at = 0;
    uint64_t done = 0;
    uint32_t crc = ::crc32(0, nullptr, 0);
    while (done < total) {
        if (at == have && pack) {
            have = fread(in.get(), 1, size_t(std::min<uint64_t>(1 << 16, pack)), z.file.f);
            if (!have) return "damaged_archive";
            pack -= have; at = 0;
        }
        SizeT dst = SizeT(std::min<uint64_t>(1 << 16, total - done)), src = have - at;
        ELzmaStatus st;
        SRes rc = SZ_OK;
        if (co.MethodID == Copy) { dst = src = std::min(dst, src); memcpy(out.get(), in.get() + at, src); }
        else if (co.MethodID == Lzma) rc = LzmaDec_DecodeToBuf(&d.a, out.get(), &dst, in.get() + at, &src, LZMA_FINISH_ANY, &st);
        else rc = Lzma2Dec_DecodeToBuf(&d.b, out.get(), &dst, in.get() + at, &src, LZMA_FINISH_ANY, &st);
        if (rc != SZ_OK || (!dst && !src)) return "damaged_archive";
        at += src;
        size_t first = size_t(done < skip ? std::min<uint64_t>(dst, skip - done) : 0);
        done += dst;
        if (size_t n = dst - first) { crc = ::crc32(crc, out.get() + first, uInt(n)); if (!sink(out.get() + first, n)) return "stopped"; }
        else if (!sink(nullptr, 0)) return "stopped";
    }
    if (SzBitWithVals_Check(&db.CRCs, index) && db.CRCs.Vals[index] != crc) return "damaged_archive";
    return "";
}

constexpr char kUnpackExt[] = " 3ds cci iso cso chd rvz gcm gcz wbfs wua wux wud pbp cdi ", kSheetExt[] = " cue gdi m3u ";

}

bool find_packed_game(const std::string &path, PackedGame &out, std::string &error) {
    error.clear();
    FileSource s(path);
    if (!s.f) return false;
    bool zip = s.is(0, "PK\x03\x04", 4), seven = s.is(0, "7z\xBC\xAF\x27\x1C", 6);
    if (s.is(0, "Rar!\x1A\x07", 6)) { error = "rar_unsupported"; return false; }
    if (!zip && !seven) return false;
    int files = 0, games = 0, carts = 0, sheets = 0;
    PackedGame other;
    auto see = [&](const std::string &name, uint64_t size, uint32_t i) {
        auto x = extension(name);
        files++;
        sheets += in_list(kSheetExt, x);
        bool cart = in_list(kCartExt, x), game = in_list(kUnpackExt, x);
        carts += cart; games += game;
        PackedGame g{basename(name), size, i, seven};
        if (game || (seven && cart)) out = g; else other = g;
    };
    if (zip) {
        std::vector<ZipEntry> es;
        std::string e;
        if (!zip_entries(s, es, e)) return false;       // identify() reports it
        for (size_t i = 0; i < es.size(); i++) see(es[i].name, es[i].usize, uint32_t(i));
        if (!games && !sheets) return false;
    } else {
        SevenZip z(path);
        if (z.rc != SZ_OK) { error = sz_error(z.rc); return false; }
        for (uint32_t i = 0; i < z.db.NumFiles; i++) if (!SzArEx_IsDir(&z.db, i)) see(z.name(i), SzArEx_GetFileSize(&z.db, i), i);
    }
    if (sheets) error = "unpack_first";
    else if (games + carts > 1) error = "multiple_roms_in_archive";
    else if (!(games + carts) && files == 1) out = other;      // the content decides, or the user
    else if (!(games + carts)) error = "no_rom_in_archive";
    return error.empty();
}

std::string unpack_game(const std::string &path, const PackedGame &g, const std::string &to, bool prepared, const std::function<bool()> &go_on) {
    std::unique_ptr<FILE, int (*)(FILE *)> f(fopen(to.c_str(), prepared ? "r+b" : "wb"), fclose);
    if (!f) return "write_failed";
    setvbuf(f.get(), nullptr, _IOFBF, 256 * 1024);
    bool disk = true, stopped = false;
    Sink sink = [&](const uint8_t *p, size_t n) {
        if (n && fwrite(p, 1, n, f.get()) != n) { disk = false; return false; }
        if (go_on && !go_on()) { stopped = true; return false; }
        return true;
    };
    std::string e;
    if (g.seven) {
        SevenZip z(path);
        e = z.rc != SZ_OK ? sz_error(z.rc) : g.index >= z.db.NumFiles ? "damaged_archive" : seven_stream(z, g.index, sink);
    } else {
        FileSource s(path);
        std::vector<ZipEntry> es;
        if (!s.f || !zip_entries(s, es, e) || g.index >= es.size() || !zip_stream(s, es[g.index], sink)) e = "damaged_archive";
    }
    if (fclose(f.release()) != 0) disk = false;
    return stopped ? "stopped" : !disk ? "write_failed" : e;
}

}
