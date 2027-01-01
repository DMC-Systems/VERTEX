// SPDX-License-Identifier: GPL-2.0-only
#include <vertex/update.hpp>
#include <vertex/util.hpp>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <json.hpp>
#include <map>
#include <memory>
#include <sys/stat.h>
#include <vector>
#include <zlib.h>

namespace vertex {

namespace {

class Sha256 {
public:
    void add(const void *data, size_t n) {
        auto *p = static_cast<const uint8_t *>(data);
        total_ += n;
        while (n) {
            size_t k = std::min(n, sizeof buf_ - fill_);
            memcpy(buf_ + fill_, p, k); fill_ += k; p += k; n -= k;
            if (fill_ == sizeof buf_) { block(buf_); fill_ = 0; }
        }
    }
    std::string hex() {
        uint64_t bits = total_ * 8;
        uint8_t pad[72] = {0x80};
        size_t n = (fill_ < 56 ? 56 : 120) - fill_;
        for (int i = 0; i < 8; i++) pad[n + i] = uint8_t(bits >> (56 - 8 * i));
        add(pad, n + 8);
        char out[65];
        for (int i = 0; i < 8; i++) snprintf(out + i * 8, 9, "%08x", h_[i]);
        return out;
    }
private:
    static uint32_t rot(uint32_t x, int n) { return x >> n | x << (32 - n); }
    void block(const uint8_t *p) {
        static const uint32_t k[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        uint32_t w[64], s[8];
        for (int i = 0; i < 16; i++) w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(s, h_, sizeof s);
        for (int i = 0; i < 64; i++) {
            uint32_t a = s[7] + (rot(s[4], 6) ^ rot(s[4], 11) ^ rot(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
            uint32_t b = (rot(s[0], 2) ^ rot(s[0], 13) ^ rot(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
            s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + a; s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = a + b;
        }
        for (int i = 0; i < 8; i++) h_[i] += s[i];
    }
    uint32_t h_[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint8_t buf_[64]; size_t fill_ = 0; uint64_t total_ = 0;
};

using File = std::unique_ptr<FILE, int (*)(FILE *)>;
File open_file(const std::string &p, const char *mode) { return File(fopen(p.c_str(), mode), fclose); }
uint16_t le16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t *p) { return uint32_t(le16(p)) | uint32_t(le16(p + 2)) << 16; }

struct Entry { uint32_t csize, usize, offset; uint16_t method; };
using Entries = std::map<std::string, Entry>;
constexpr size_t kChunk = 256 * 1024;

// Packages stay below 2 GiB, so ZIP64 is not needed.
bool read_entries(FILE *f, Entries &out) {
    if (fseeko(f, 0, SEEK_END)) return false;
    int64_t size = ftello(f);
    if (size < 22 || size > 0x7fffffff) return false;
    size_t n = size_t(std::min<int64_t>(size, 22 + 0xffff));
    std::vector<uint8_t> t(n);
    if (fseeko(f, size - int64_t(n), SEEK_SET) || fread(t.data(), 1, n, f) != n) return false;
    size_t e = n - 21;
    while (e-- > 0) if (!memcmp(&t[e], "PK\5\6", 4)) break;
    if (e == size_t(-1)) return false;
    uint32_t count = le16(&t[e + 10]), len = le32(&t[e + 12]), off = le32(&t[e + 16]);
    if (len > (4u << 20) || int64_t(off) + len > size) return false;
    std::vector<uint8_t> cd(len);
    if (fseeko(f, off, SEEK_SET) || fread(cd.data(), 1, len, f) != len) return false;
    for (size_t q = 0; count--;) {
        if (q + 46 > len || memcmp(&cd[q], "PK\1\2", 4)) return false;
        size_t nl = le16(&cd[q + 28]), skip = 46 + nl + le16(&cd[q + 30]) + le16(&cd[q + 32]);
        if (q + skip > len) return false;
        std::string name(reinterpret_cast<char *>(&cd[q + 46]), nl);
        Entry en{le32(&cd[q + 20]), le32(&cd[q + 24]), le32(&cd[q + 42]), le16(&cd[q + 10])};
        if (le16(&cd[q + 8]) & 1 || (en.method != 0 && en.method != 8) || int64_t(en.offset) + en.csize > size) return false;
        if (!name.empty() && name.back() != '/' && !out.emplace(name, en).second) return false;
        q += skip;
    }
    return true;
}

// Streams one entry into sink(data, size); false from it stops.
template <class F> bool unpack(FILE *f, const Entry &e, F sink) {
    uint8_t h[30];
    if (fseeko(f, e.offset, SEEK_SET) || fread(h, 1, 30, f) != 30 || memcmp(h, "PK\3\4", 4) || fseeko(f, le16(h + 26) + le16(h + 28), SEEK_CUR)) return false;
    std::vector<uint8_t> in(kChunk), out(kChunk);
    uint64_t left = e.csize, total = 0;
    if (e.method == 0) {
        while (left) { size_t k = fread(in.data(), 1, size_t(std::min<uint64_t>(left, kChunk)), f); if (!k || !sink(in.data(), k)) return false; left -= k; }
        return e.csize == e.usize;
    }
    z_stream z{};
    if (inflateInit2(&z, -15) != Z_OK) return false;
    int rc = Z_OK; bool ok = true;
    while (ok && rc != Z_STREAM_END) {
        if (!z.avail_in) { size_t k = fread(in.data(), 1, size_t(std::min<uint64_t>(left, kChunk)), f); if (!k) { ok = false; break; } left -= k; z.next_in = in.data(); z.avail_in = uInt(k); }
        z.next_out = out.data(); z.avail_out = uInt(kChunk);
        rc = inflate(&z, Z_NO_FLUSH);
        size_t n = kChunk - z.avail_out;
        total += n;
        ok = (rc == Z_OK || rc == Z_STREAM_END) && total <= e.usize && (!n || sink(out.data(), n));
    }
    inflateEnd(&z);
    return ok && total == e.usize;
}

bool text(FILE *f, const Entries &es, const char *name, std::string &out) {
    auto it = es.find(name);
    out.clear();
    return it != es.end() && it->second.usize <= (1u << 20) && unpack(f, it->second, [&](const uint8_t *p, size_t n) { out.append(reinterpret_cast<const char *>(p), n); return true; });
}

constexpr const char *kExefs = "atmosphere/contents/0100000000001000/exefs.nsp";
constexpr const char *kTexts[] = {"vertex/cores/filters/Scanline2x.filt", "vertex/whats_new.de.txt", "vertex/whats_new.en.txt", "vertex/version.txt", "vertex/SHA256SUMS"};

// Only places that belong to VERTEX itself, never games, saves or settings.
bool allowed(const std::string &n) {
    if (n == kExefs || n == "lib/uamrt.dnro" || n == "switch/VERTEX-Recovery.nro") return true;
    for (auto t : kTexts) if (n == t) return true;
    for (size_t p = 0; p <= n.size();) { auto e = std::min(n.find('/', p), n.size()); auto c = n.substr(p, e - p); if (c.empty() || c.find_first_not_of('.') == c.npos || c.find_first_of("\\:*?\"<>|\r\n") != c.npos) return false; p = e + 1; }
    for (auto d : {"vertex/bin/", "vertex/cores/", "vertex/emulators/", "vertex/docs/", "vertex/licenses/", "vertex/bios/PPSSPP/"}) if (n.starts_with(d)) return true;
    return false;
}

bool parse_sums(const std::string &s, std::map<std::string, std::string> &out) {
    for (size_t p = 0; p < s.size();) {
        auto e = std::min(s.find('\n', p), s.size());
        auto l = s.substr(p, e - p);
        if (l.size() < 67 || l.compare(64, 2, "  ") || l.find_first_not_of("0123456789abcdef") != 64) return false;
        out[l.substr(66)] = l.substr(0, 64);
        p = e + 1;
    }
    return !out.empty();
}

std::string trim(std::string s) {
    while (!s.empty() && strchr(" \r\n\t", s.back())) s.pop_back();
    s.erase(0, std::min(s.find_first_not_of(" \r\n\t"), s.size()));
    return s;
}

// Keeps the bullet points of Markdown as plain lines.
std::string points(const std::string &md) {
    std::string r;
    for (size_t p = 0; p < md.size();) {
        auto e = std::min(md.find('\n', p), md.size());
        auto l = trim(md.substr(p, e - p));
        if (l.starts_with("- ") || l.starts_with("* ")) { l = trim(l.substr(2)); std::erase_if(l, [](char c) { return c == '*' || c == '`'; }); r += (r.empty() ? "" : "\n") + l; }
        p = e + 1;
    }
    return r.substr(0, 4000);
}

std::string between(const std::string &s, const std::string &a, const std::string &b) {
    auto i = s.find(a);
    if (i == s.npos) return "";
    i += a.size();
    return s.substr(i, s.find(b, i) - i);
}

}

int compare_versions(const std::string &a, const std::string &b) {
    auto split = [](const std::string &s) {
        std::vector<std::string> v[2];
        auto d = s.find('-');
        for (int k = 0; k < 2; k++) {
            auto t = k == 0 ? s.substr(0, d) : d == s.npos ? "" : s.substr(d + 1);
            for (size_t p = 0; !t.empty() && p <= t.size();) { auto e = std::min(t.find('.', p), t.size()); v[k].push_back(t.substr(p, e - p)); p = e + 1; }
        }
        return std::pair(v[0], v[1]);
    };
    auto part = [](const std::string &x, const std::string &y) {
        bool nx = !x.empty() && x.find_first_not_of("0123456789") == x.npos, ny = !y.empty() && y.find_first_not_of("0123456789") == y.npos;
        if (nx && ny) { auto p = strtoull(x.c_str(), nullptr, 10), q = strtoull(y.c_str(), nullptr, 10); return p < q ? -1 : p > q; }
        if (nx != ny) return nx ? -1 : 1;
        int c = x.compare(y);
        return c < 0 ? -1 : c > 0;
    };
    auto [na, pa] = split(a); auto [nb, pb] = split(b);
    for (size_t i = 0; i < std::max(na.size(), nb.size()); i++) if (int c = part(i < na.size() ? na[i] : "0", i < nb.size() ? nb[i] : "0")) return c;
    if (pa.empty() || pb.empty()) return pa.empty() == pb.empty() ? 0 : pa.empty() ? 1 : -1;
    for (size_t i = 0; i < std::min(pa.size(), pb.size()); i++) if (int c = part(pa[i], pb[i])) return c;
    return pa.size() < pb.size() ? -1 : pa.size() > pb.size();
}

// VERTEX-<version>.zip always works. VERTEX-<version>-update-from-<current>.zip
// is much smaller and preferred when it fits the installed version.
// The release text holds the English points under "### Highlights" and the
// German ones in a hidden block "<!-- de ... -->".
std::optional<Release> newest_release(const std::string &body, const std::string &current) {
    auto j = nlohmann::json::parse(body, nullptr, false);
    if (j.is_object()) j = nlohmann::json::array({j});
    if (!j.is_array()) return {};
    std::optional<Release> best;
    auto str = [](const nlohmann::json &o, const char *k) { auto i = o.find(k); return i != o.end() && i->is_string() ? i->get<std::string>() : std::string(); };
    for (auto &r : j) {
        if (!r.is_object() || (r.contains("draft") && r["draft"] == true) || !r.contains("assets") || !r["assets"].is_array()) continue;
        Release n;
        auto v = n.info.version = str(r, "tag_name").substr(str(r, "tag_name").starts_with("v") ? 1 : 0);
        if (v.empty() || v.size() > 40 || compare_versions(v, current) <= 0 || (best && compare_versions(v, best->info.version) <= 0)) continue;
        for (auto &want : {"VERTEX-" + v + ".zip", "VERTEX-" + v + "-update-from-" + current + ".zip"})
            for (auto &a : r["assets"]) if (a.is_object() && str(a, "name") == want && str(a, "browser_download_url").starts_with("https://github.com/")) {
                n.url = str(a, "browser_download_url");
                n.info.size = a.contains("size") && a["size"].is_number_unsigned() ? a["size"].get<uint64_t>() : 0;
                auto d = str(a, "digest");
                n.sha256 = d.starts_with("sha256:") ? d.substr(7) : "";
            }
        if (n.url.empty()) continue;
        auto md = str(r, "body");
        n.info.notes_en = points(between(md, "### Highlights", "\n### "));
        if (n.info.notes_en.empty()) n.info.notes_en = points(md);
        n.info.notes_de = points(between(md, "<!-- de", "-->"));
        if (n.info.notes_de.empty()) n.info.notes_de = n.info.notes_en;
        best = n;
    }
    return best;
}

std::optional<UpdateInfo> read_package(const std::string &zip) {
    auto f = open_file(zip, "rb");
    Entries es; std::string sums; UpdateInfo r;
    if (!f || !read_entries(f.get(), es) || !text(f.get(), es, "vertex/SHA256SUMS", sums) || !text(f.get(), es, "vertex/version.txt", r.version)) return {};
    r.version = trim(r.version);
    if (r.version.empty() || r.version.size() > 40) return {};
    if (text(f.get(), es, "vertex/whats_new.de.txt", r.notes_de)) r.notes_de = points(r.notes_de);
    if (text(f.get(), es, "vertex/whats_new.en.txt", r.notes_en)) r.notes_en = points(r.notes_en);
    r.size = uint64_t(std::max<int64_t>(0, file_size(zip)));
    return r;
}

std::string file_sha256(const std::string &path, const std::function<bool(uint64_t, uint64_t)> &progress) {
    auto f = open_file(path, "rb");
    if (!f) return "";
    Sha256 h; std::vector<uint8_t> b(kChunk);
    uint64_t done = 0, total = uint64_t(std::max<int64_t>(0, file_size(path)));
    while (size_t k = fread(b.data(), 1, b.size(), f.get())) { h.add(b.data(), k); done += k; if (progress && !progress(done, total)) return ""; }
    return ferror(f.get()) ? "" : h.hex();
}

std::string stage_update(const Paths &p, const std::string &zip, const std::string &current, const std::function<bool(uint64_t, uint64_t)> &progress) {
    auto dir = p.update(), files = dir + "/files", card = p.card();
    remove((dir + "/ready").c_str());
    remove_tree(files);
    auto f = open_file(zip, "rb");
    Entries es; std::string t, version;
    std::map<std::string, std::string> want, have;
    if (!f || !read_entries(f.get(), es) || !text(f.get(), es, "vertex/version.txt", version) || !text(f.get(), es, "vertex/SHA256SUMS", t) || !parse_sums(t, want)) return "not_a_package";
    if (compare_versions(trim(version), current) < 0) return "older_version";
    for (auto &[n, e] : es) if (!allowed(n)) return "foreign_file";
    for (auto &[n, h] : want) if (!allowed(n)) return "foreign_file";
    if (read_file(p.root + "/SHA256SUMS", t)) parse_sums(t, have);

    std::vector<std::string> todo;
    uint64_t total = 0, done = 0;
    for (auto &[n, h] : want) {
        bool same = have.count(n) && have[n] == h && exists(card + "/" + n);
        if (same) continue;
        if (!es.count(n)) return "wrong_base";          // small package for another version
        if (n != kExefs) todo.push_back(n);
        total += es[n].usize;
    }
    if (todo.empty() && trim(version) == current) return "already_installed";
    for (auto n : kTexts) if (es.count(n)) { todo.push_back(n); total += es[n].usize; }
    // The system service comes last: everything else must be in place by then.
    if (es.count(kExefs) && want.count(kExefs) && !(have.count(kExefs) && have[kExefs] == want[kExefs] && exists(card + "/" + kExefs))) todo.push_back(kExefs);

    std::string list;
    for (auto &n : todo) {
        auto out = files + "/" + n;
        make_dirs(out.substr(0, out.rfind('/')));
        auto o = open_file(out, "wb");
        if (!o) return "write_failed";
        Sha256 h; bool disk = true, go = true;
        bool ok = unpack(f.get(), es[n], [&](const uint8_t *b, size_t k) {
            h.add(b, k);
            disk = fwrite(b, 1, k, o.get()) == k;
            done += k;
            go = !progress || progress(done, total);
            return disk && go;
        });
        if (fclose(o.release())) disk = false;
        if (!go) { remove_tree(files); return "cancelled"; }
        if (!disk) { remove_tree(files); return "write_failed"; }
        if (!ok || (want.count(n) && h.hex() != want[n])) { remove_tree(files); return "damaged_package"; }
        list += n + "\n";
    }
    if (!write_file_atomic(dir + "/list.txt", list) || !write_file_atomic(dir + "/ready", trim(version) + "\n")) return "write_failed";
    return "";
}

}
