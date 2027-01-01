// SPDX-License-Identifier: GPL-2.0-only
// Small HTTP/1.1 server for one trusted browser on the local network.
// Request bodies are streamed to the SD card, never buffered as a whole.
#include <vertex/update.hpp>
#include <vertex/util.hpp>
#include <vertex/webserver.hpp>
#include <vertex/report.hpp>
#include <algorithm>
#include <new>
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <json.hpp>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

using nlohmann::json;

namespace vertex {

namespace {
constexpr size_t kMaxHeader = 16 * 1024, kMaxJson = 64 * 1024, kMaxCover = 8u << 20, kIoBuffer = 256 * 1024;
constexpr size_t kMaxConnections = 8, kMaxUploads = 512;
constexpr uint64_t kMaxChunk = 64ull << 20, kFat32Max = 0xFFFFFFFFull;
constexpr int kMaxPinFailures = 5, kPinLockSeconds = 30;

int64_t mono() { return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double monof() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

bool same_secret(const std::string &a, const std::string &b) {
    if (a.size() != b.size() || a.empty()) return false;
    unsigned char d = 0;
    for (size_t i = 0; i < a.size(); i++) d |= a[i] ^ b[i];
    return d == 0;
}

bool is_private(uint32_t host_order) {
    uint8_t a = host_order >> 24, b = host_order >> 16;
    return a == 10 || a == 127 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168) || (a == 169 && b == 254);
}

std::string url_decode(std::string_view s) {
    std::string r;
    auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) { r += char(hex(s[i + 1]) * 16 + hex(s[i + 2])); i += 2; }
        else r += s[i];
    }
    return r;
}

bool parse_u64(const std::string &s, uint64_t &v) {
    if (s.empty() || s.size() > 19) return false;
    v = 0;
    for (char c : s) { if (c < '0' || c > '9') return false; v = v * 10 + (c - '0'); }
    return true;
}

const char *status_name(ImportStatus s) {
    switch (s) {
        case ImportStatus::Added: return "added"; case ImportStatus::Duplicate: return "duplicate";
        case ImportStatus::NeedsPlatform: return "needs_platform"; case ImportStatus::BiosAdded: return "bios_added";
        case ImportStatus::Staged: return "staged"; default: return "rejected";
    }
}
std::string str(const json &j, const char *k) { auto i = j.find(k); return i != j.end() && i->is_string() ? i->get<std::string>() : ""; }
std::string dump(const json &j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }
}

struct WebServer::Upload {
    std::mutex io;                  // one writer per upload
    std::string id, name, set, path;
    uint64_t size = 0;
    std::atomic<uint64_t> received{0};
    std::atomic<bool> active{false}, cancelled{false};
    std::atomic<double> speed{0};
};

struct WebServer::Request {
    std::string method, path;
    std::map<std::string, std::string> query, headers;
    uint64_t length = 0;
    bool keep_alive = true;
};

struct WebServer::Conn {
    int fd = -1;
    std::atomic<bool> done{false};
    std::thread thread;
    std::string buf;                // read but not consumed

    bool wait(short ev, int ms) { pollfd p{fd, ev, 0}; return ::poll(&p, 1, ms) > 0 && !(p.revents & (POLLERR | POLLNVAL)); }
    ssize_t recv_some(void *out, size_t n) {
        if (!buf.empty()) { n = std::min(n, buf.size()); memcpy(out, buf.data(), n); buf.erase(0, n); return n; }
        if (!wait(POLLIN, 20000)) return -1;
        return ::recv(fd, out, n, 0);
    }
    bool send_all(const char *p, size_t n) {
        while (n) {
            if (!wait(POLLOUT, 20000)) return false;
            ssize_t k = ::send(fd, p, n, MSG_NOSIGNAL);
            if (k <= 0) { if (k < 0 && (errno == EAGAIN || errno == EINTR)) continue; return false; }
            p += k; n -= k;
        }
        return true;
    }
    bool body(std::string &out, uint64_t n) {
        out.clear();
        char tmp[4096];
        while (out.size() < n) { ssize_t k = recv_some(tmp, std::min<uint64_t>(sizeof tmp, n - out.size())); if (k <= 0) return false; out.append(tmp, k); }
        return true;
    }
    bool respond(int code, const std::string &data, const char *type = "application/json", const std::string &extra = "", bool keep = true) {
        const char *t = code == 200 ? "OK" : code == 201 ? "Created" : code == 401 ? "Unauthorized" : code == 403 ? "Forbidden" : code == 404 ? "Not Found" : code == 409 ? "Conflict" : code == 413 ? "Payload Too Large" : code == 429 ? "Too Many Requests" : code == 507 ? "Insufficient Storage" : code >= 500 ? "Server Error" : "Bad Request";
        std::string h = "HTTP/1.1 " + std::to_string(code) + " " + t + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(data.size()) +
            "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
            "Content-Security-Policy: default-src 'self'; img-src 'self' data: blob:; style-src 'self' 'unsafe-inline'; script-src 'self' 'unsafe-inline'; frame-ancestors 'none'\r\n" +
            extra + (keep ? "Connection: keep-alive\r\n\r\n" : "Connection: close\r\n\r\n");
        return send_all(h.data(), h.size()) && send_all(data.data(), data.size()) && keep;
    }
    bool error(int code, const char *e, bool keep = true) { return respond(code, std::string("{\"error\":\"") + e + "\"}", "application/json", "", keep); }
};

WebServer::WebServer(Library &l, Importer &i, WebServerConfig c) : lib_(l), imp_(i), cfg_(std::move(c)) {}
WebServer::~WebServer() { stop(); }

void WebServer::new_pin_locked() {
    char b[8];
    uint32_t v;
    do v = random_u32(); while (v >= 4294960000u);  // no modulo bias
    snprintf(b, sizeof b, "%04u", v % 10000);
    pin_ = b;
}

std::string WebServer::pin() const { std::lock_guard lk(mutex_); return pin_; }
bool WebServer::client_connected() const { std::lock_guard lk(mutex_); return !token_.empty() && mono() - last_seen_ < 15; }

void WebServer::cleanup_stale() {
    // Leftovers cannot be resumed after a restart because their owner's
    // session is gone, so they are removed instead of filling the SD card.
    auto dir = lib_.paths().incoming();
    for (auto &n : list_dir(dir)) remove_tree(dir + "/" + n);
}

bool WebServer::start() {
    if (running_) return true;
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(cfg_.port);
    socklen_t len = sizeof a;
    if (::bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) || ::listen(fd, 8) || ::getsockname(fd, reinterpret_cast<sockaddr *>(&a), &len)) { ::close(fd); return false; }
    port_ = ntohs(a.sin_port);
    listen_fd_ = fd;
    make_dirs(lib_.paths().incoming());
    cleanup_stale();
    {
        std::lock_guard lk(mutex_);
        new_pin_locked();
        token_.clear();
        failed_pins_ = 0;
        locked_until_ = 0;
        uploads_.clear();
    }
    running_ = true;
    accept_thread_ = std::thread([this] { accept_loop(); });
    return true;
}

void WebServer::stop() {
    if (!running_.exchange(false)) return;
    if (accept_thread_.joinable()) accept_thread_.join();
    ::close(listen_fd_);
    listen_fd_ = -1;
    for (auto &c : conns_) ::shutdown(c->fd, SHUT_RDWR);
    for (auto &c : conns_) { if (c->thread.joinable()) c->thread.join(); ::close(c->fd); }
    conns_.clear();
    std::lock_guard lk(mutex_);
    uploads_.clear();
    token_.clear();
    cleanup_stale();
}

void WebServer::accept_loop() {
    while (running_) {
        for (size_t i = 0; i < conns_.size();) {
            if (conns_[i]->done) { conns_[i]->thread.join(); ::close(conns_[i]->fd); conns_.erase(conns_.begin() + i); } else i++;
        }
        pollfd p{listen_fd_, POLLIN, 0};
        if (::poll(&p, 1, 200) <= 0) continue;
        sockaddr_in a{};
        socklen_t len = sizeof a;
        int fd = ::accept(listen_fd_, reinterpret_cast<sockaddr *>(&a), &len);
        if (fd < 0) continue;
        if (conns_.size() >= kMaxConnections || (!cfg_.allow_non_private_clients && !is_private(ntohl(a.sin_addr.s_addr)))) { ::close(fd); continue; }
        int one = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        // An exception that leaves a thread would end the whole menu, so a request
        // that runs out of memory only fails, and the browser can try again.
        try {
            auto n = std::make_unique<Conn>();
            auto *c = n.get();
            c->fd = fd;
            conns_.reserve(kMaxConnections);
            n->thread = std::thread([this, c] {
                try { serve(*c); }
                catch (const std::bad_alloc &) { try { c->error(500, "out_of_memory", false); } catch (...) {} }
                catch (...) { try { c->error(500, "console_error", false); } catch (...) {} }
                ::shutdown(c->fd, SHUT_RDWR);
                c->done = true;
            });
            conns_.push_back(std::move(n));
        } catch (...) { ::close(fd); }
    }
}

void WebServer::serve(Conn &c) {
    while (running_) {
        size_t end;
        while ((end = c.buf.find("\r\n\r\n")) == c.buf.npos) {
            if (c.buf.size() > kMaxHeader) { c.error(413, "header_too_large", false); return; }
            char tmp[4096];
            int idle = 0;
            while (running_ && !c.wait(POLLIN, 250)) if (++idle > 60) return;
            if (!running_) return;
            ssize_t k = ::recv(c.fd, tmp, sizeof tmp, 0);
            if (k <= 0) return;
            c.buf.append(tmp, k);
        }
        Request rq;
        std::string head = c.buf.substr(0, end);
        c.buf.erase(0, end + 4);
        size_t eol = head.find("\r\n"), s1 = head.find(' '), s2 = head.find(' ', s1 + 1);
        if (eol == head.npos) eol = head.size();
        if (s1 == head.npos || s2 == head.npos || s2 > eol) { c.error(400, "bad_request", false); return; }
        rq.method = head.substr(0, s1);
        std::string target = head.substr(s1 + 1, s2 - s1 - 1);
        if (auto q = target.find('?'); q != target.npos) {
            std::string qs = target.substr(q + 1);
            target.resize(q);
            for (size_t p = 0; p <= qs.size();) {
                auto e = qs.find('&', p);
                if (e == qs.npos) e = qs.size();
                auto kv = qs.substr(p, e - p);
                auto eq = kv.find('=');
                if (eq != kv.npos) rq.query[url_decode(kv.substr(0, eq))] = url_decode(kv.substr(eq + 1));
                p = e + 1;
            }
        }
        rq.path = url_decode(target);
        for (size_t p = eol + 2; p < head.size();) {
            auto e = head.find("\r\n", p);
            if (e == head.npos) e = head.size();
            auto line = head.substr(p, e - p);
            auto col = line.find(':');
            if (col != line.npos) {
                auto v = line.substr(col + 1);
                v.erase(0, v.find_first_not_of(" \t") == v.npos ? v.size() : v.find_first_not_of(" \t"));
                rq.headers[lower(line.substr(0, col))] = v;
            }
            p = e + 2;
        }
        if (rq.headers.count("transfer-encoding")) { c.error(400, "chunked_unsupported", false); return; }
        if (rq.headers.count("content-length") && !parse_u64(rq.headers["content-length"], rq.length)) { c.error(400, "bad_request", false); return; }
        rq.keep_alive = lower(rq.headers["connection"]) != "close";
        if (!handle(c, rq) || !rq.keep_alive) return;
    }
}

bool WebServer::authorized(const Request &rq) const {
    auto it = rq.headers.find("cookie");
    if (it == rq.headers.end()) return false;
    auto p = it->second.find("vertex_session=");
    if (p == it->second.npos || (p > 0 && it->second[p - 1] != ' ' && it->second[p - 1] != ';')) return false;
    auto v = it->second.substr(p + 15);
    v = v.substr(0, v.find(';'));
    std::lock_guard lk(mutex_);
    if (!same_secret(v, token_)) return false;
    last_seen_ = mono();
    return true;
}

bool WebServer::handle(Conn &c, Request &rq) {
    // Every early return below leaves the body unread, hence keep=false there.
    bool has_body = rq.length > 0;
    // Host check: a web page from the internet cannot reach us via DNS rebinding.
    auto host = rq.headers["host"], me = cfg_.ip + ":" + std::to_string(port_);
    if (host != me && !(port_ == 80 && host == cfg_.ip)) return c.error(403, "wrong_host", false);
    bool write = rq.method != "GET" && rq.method != "HEAD";
    if (write && rq.headers["origin"] != "http://" + host) return c.error(403, "wrong_origin", false);

    if (rq.method == "GET" && (rq.path == "/" || rq.path == "/index.html")) return c.respond(200, cfg_.index_html, "text/html; charset=utf-8");
    if (rq.path == "/favicon.ico") return c.error(404, "not_found", !has_body);

    if (rq.method == "POST" && rq.path == "/api/session") {
        if (rq.length > 256) return c.error(413, "too_large", false);
        std::string b;
        if (!c.body(b, rq.length)) return false;
        auto j = json::parse(b, nullptr, false);
        std::unique_lock lk(mutex_);
        if (mono() < locked_until_) { lk.unlock(); return c.error(429, "locked"); }
        if (!j.is_object() || !same_secret(str(j, "pin"), pin_)) {
            if (++failed_pins_ >= kMaxPinFailures) { failed_pins_ = 0; locked_until_ = mono() + kPinLockSeconds; new_pin_locked(); lk.unlock(); return c.error(429, "locked"); }
            lk.unlock();
            return c.error(401, "wrong_pin");
        }
        failed_pins_ = 0;
        token_ = random_hex(24);        // a new login replaces the previous browser
        last_seen_ = mono();
        auto cookie = "Set-Cookie: vertex_session=" + token_ + "; HttpOnly; SameSite=Strict; Path=/\r\n";
        lk.unlock();
        return c.respond(200, "{\"ok\":true}", "application/json", cookie);
    }

    if (!authorized(rq)) return c.error(401, "login_required", !has_body);

    std::vector<std::string> part;
    for (size_t p = 1; p < rq.path.size();) { auto e = rq.path.find('/', p); if (e == rq.path.npos) e = rq.path.size(); part.push_back(rq.path.substr(p, e - p)); p = e + 1; }
    if (part.size() < 2 || part[0] != "api") return c.error(404, "not_found", !has_body);
    const auto &what = part[1];

    if (what == "uploads" && part.size() == 3 && rq.method == "PUT") return put_chunk(c, rq, part[2]);

    bool cover_put = what == "games" && part.size() == 4 && part[3] == "cover" && rq.method == "PUT";
    if (rq.length > (cover_put ? kMaxCover : kMaxJson)) return c.error(413, "too_large", false);
    std::string body;
    if (!c.body(body, rq.length)) return false;
    auto j = cover_put || body.empty() ? json::object() : json::parse(body, nullptr, false);
    if (!j.is_object()) return c.error(400, "bad_json");

    if (what == "logs" && rq.method == "GET") return c.respond(200, collect_logs(lib_.paths()), "text/plain; charset=utf-8", "Content-Disposition: attachment; filename=\"VERTEX-logs.txt\"\r\n");
    if (what == "state" && rq.method == "GET") return c.respond(200, state_json());

    if (what == "uploads" && part.size() == 2 && rq.method == "POST") {
        auto name = safe_component(str(j, "name")), set = str(j, "set");
        if (!set.empty() && (set = safe_component(set)).empty()) return c.error(400, "invalid_name");
        uint64_t size = j.contains("size") && j["size"].is_number_unsigned() ? j["size"].get<uint64_t>() : 0;
        if (name.empty() || size == 0) return c.error(400, "invalid_name");
        std::unique_lock lk(mutex_);
        for (auto &[id, u] : uploads_)
            if (u->name == name && u->size == size && u->set == set && !u->cancelled) {     // resume
                auto r = dump({{"id", id}, {"offset", u->received.load()}});
                lk.unlock();
                return c.respond(200, r);
            }
        if (uploads_.size() >= kMaxUploads) { lk.unlock(); return c.error(429, "too_many_uploads"); }
        uint64_t pending = 0;
        for (auto &[id, u] : uploads_) pending += u->size - std::min(u->size, u->received.load());
        uint64_t space = cfg_.free_space ? cfg_.free_space() : 0;
        if (size > space || pending + cfg_.reserve > space - size) { lk.unlock(); return c.error(507, "no_space"); }
        auto u = std::make_shared<Upload>();
        u->id = random_hex(8); u->name = name; u->set = set; u->size = size;
        auto dir = lib_.paths().incoming() + (set.empty() ? "" : "/set-" + set);
        make_dirs(dir);
        u->path = dir + "/" + (set.empty() ? u->id + ".part" : name);
        if (!set.empty() && exists(u->path)) { lk.unlock(); return c.error(409, "file_exists"); }
        bool ok;
        if (size > kFat32Max) ok = cfg_.create_big_file && cfg_.create_big_file(u->path, size);
        else { FILE *f = fopen(u->path.c_str(), "wb"); ok = f != nullptr; if (f) fclose(f); }
        if (!ok) { lk.unlock(); return c.error(size > kFat32Max ? 413 : 500, size > kFat32Max ? "file_too_large" : "write_failed"); }
        uploads_[u->id] = u;
        lk.unlock();
        return c.respond(201, dump({{"id", u->id}, {"offset", 0}}));
    }
    if (what == "uploads" && part.size() == 4 && part[3] == "finish" && rq.method == "POST") {
        // Unpacking a large game takes minutes. Browsers give up on a silent
        // connection, so the answer starts early and blanks keep it alive.
        int status = 200;
        bool started = false;
        double last = monof();
        auto r = finish_upload(part[2], str(j, "platform"), status, [&] {
            if (monof() - last < 2) return;
            last = monof();
            static constexpr char head[] = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n";
            if (!started) c.send_all(head, sizeof head - 1);
            started = true;
            c.send_all(" ", 1);
        });
        if (!started) return c.respond(status, r);
        c.send_all(r.data(), r.size());
        return false;
    }
    if (what == "uploads" && part.size() == 3 && rq.method == "DELETE") {
        std::shared_ptr<Upload> u;
        { std::lock_guard lk(mutex_); auto it = uploads_.find(part[2]); if (it != uploads_.end()) u = it->second; }
        if (!u) return c.error(404, "not_found");
        u->cancelled = true;
        std::lock_guard io(u->io);      // waits for a running chunk to notice
        remove_tree(u->path);
        std::lock_guard lk(mutex_);
        uploads_.erase(u->id);
        return c.respond(200, "{\"ok\":true}");
    }
    if (what == "games" && part.size() >= 3) {
        auto g = lib_.find(part[2]);
        if (!g) return c.error(404, "not_found");
        if (part.size() == 4 && part[3] == "cover" && rq.method == "GET") {
            std::string img;
            if (g->cover.empty() || !read_file(lib_.paths().covers() + "/" + g->cover, img, kMaxCover)) return c.error(404, "not_found");
            return c.respond(200, img, img.compare(0, 4, "\x89PNG") == 0 ? "image/png" : "image/jpeg");
        }
        if (g->native()) return c.error(403, "native_game");
        if (cover_put) {
            bool png = body.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0, jpg = body.compare(0, 3, "\xff\xd8\xff") == 0;
            if (!png && !jpg) return c.error(400, "not_an_image");
            auto old = g->cover;
            g->cover = g->id + "-" + random_hex(2) + (png ? ".png" : ".jpg");
            if (!write_file_atomic(lib_.paths().covers() + "/" + g->cover, body) || !lib_.upsert(*g)) return c.error(500, "write_failed");
            if (!old.empty()) remove_tree(lib_.paths().covers() + "/" + old);
            return c.respond(200, "{\"ok\":true}");
        }
        if (part.size() == 3 && rq.method == "PATCH") {
            auto field = [&](const char *k, std::string &v, size_t max) { if (j.contains(k) && j[k].is_string()) { v = j[k].get<std::string>(); if (v.size() > max) v.resize(max); } };
            auto title = g->title;
            field("title", title, 200);
            if (!title.empty()) g->title = title;
            field("genre", g->genre, 80); field("developer", g->developer, 120); field("publisher", g->publisher, 120); field("description", g->description, 4000);
            if (j.contains("year") && j["year"].is_number_integer()) g->year = std::clamp(j["year"].get<int>(), 0, 2100);
            if (j.contains("players") && j["players"].is_number_integer()) g->players = std::clamp(j["players"].get<int>(), 0, 64);
            g->edited = true;
            return lib_.upsert(*g) ? c.respond(200, "{\"ok\":true}") : c.error(500, "write_failed");
        }
        if (part.size() == 3 && rq.method == "DELETE") {
            // The page asks first and repeats the id as confirmation.
            if (str(j, "confirm") != g->id) return c.error(400, "confirmation_required");
            return lib_.remove(g->id) ? c.respond(200, "{\"ok\":true}") : c.error(500, "write_failed");
        }
    }
    return c.error(404, "not_found");
}

bool WebServer::put_chunk(Conn &c, Request &rq, const std::string &id) {
    std::shared_ptr<Upload> u;
    { std::lock_guard lk(mutex_); auto it = uploads_.find(id); if (it != uploads_.end()) u = it->second; }
    if (!u) return c.error(404, "not_found", false);
    std::unique_lock io(u->io, std::try_to_lock);
    if (!io) return c.error(409, "busy", false);
    uint64_t off = 0;
    if (!parse_u64(rq.query["offset"], off) || off != u->received) {
        c.respond(409, dump({{"error", "wrong_offset"}, {"offset", u->received.load()}}), "application/json", "", false);
        return false;
    }
    if (rq.length == 0 || rq.length > kMaxChunk || off + rq.length > u->size) return c.error(413, "too_large", false);
    int fd = ::open(u->path.c_str(), O_WRONLY);
    if (fd < 0 || ::lseek(fd, off, SEEK_SET) < 0) { if (fd >= 0) ::close(fd); return c.error(500, "write_failed", false); }

    std::unique_ptr<char[]> buf(new (std::nothrow) char[kIoBuffer]);
    if (!buf) { ::close(fd); return c.error(500, "out_of_memory", false); }
    u->active = true;
    active_++;
    uint64_t left = rq.length, mark = 0;
    double t0 = monof();
    bool net_ok = true, disk_ok = true;
    size_t fill = 0;
    while (left && running_ && !u->cancelled) {
        ssize_t k = c.recv_some(buf.get() + fill, std::min<uint64_t>(kIoBuffer - fill, left));
        if (k <= 0) { net_ok = false; }
        else { fill += k; left -= k; }
        if (fill == kIoBuffer || left == 0 || !net_ok) {
            for (size_t w = 0; w < fill;) { ssize_t n = ::write(fd, buf.get() + w, fill - w); if (n <= 0) { disk_ok = false; break; } w += n; }
            if (!disk_ok) break;
            u->received += fill;        // only bytes that are on the card count
            mark += fill;
            fill = 0;
            double t = monof();
            if (t - t0 > 0.5) { u->speed = mark / (t - t0); t0 = t; mark = 0; }
        }
        if (!net_ok) break;
    }
    if (::close(fd) != 0) disk_ok = false;
    active_--;
    u->active = false;
    { std::lock_guard lk(mutex_); last_seen_ = mono(); }
    if (!disk_ok) return c.error(500, "write_failed", false);
    if (!net_ok || left) return false;
    return c.respond(200, dump({{"offset", u->received.load()}}));
}

std::string WebServer::finish_upload(const std::string &id, const std::string &platform, int &status, const std::function<void()> &waiting) {
    std::shared_ptr<Upload> u;
    { std::lock_guard lk(mutex_); auto it = uploads_.find(id); if (it != uploads_.end()) u = it->second; }
    auto err = [&](int s, const char *e) { status = s; return std::string("{\"error\":\"") + e + "\"}"; };
    if (!u) return err(404, "not_found");
    std::lock_guard io(u->io);
    if (u->cancelled) return err(404, "not_found");
    if (u->received != u->size) return err(409, "incomplete");
    if (cfg_.on_package && u->set.empty() && extension(u->name) == "zip" && read_package(u->path)) {
        auto e = cfg_.on_package(u->path);
        { std::lock_guard lk(mutex_); uploads_.erase(u->id); }
        remove_tree(u->path);
        return dump({{"status", e.empty() ? "update_ready" : "rejected"}, {"error", e}, {"game", ""}, {"missing", json::array()}, {"candidates", json::array()}});
    }
    auto forced = platform_from_key(platform);
    ImportResult r;
    {
        std::lock_guard im(import_mutex_);
        struct Busy { std::atomic<int> &n; explicit Busy(std::atomic<int> &v) : n(v) { n++; } ~Busy() { n--; } } busy(active_);
        imp_.free_space = cfg_.free_space;
        imp_.create_big_file = cfg_.create_big_file;
        imp_.go_on = [&] { waiting(); return running_.load(); };
        if (u->set.empty()) r = imp_.import_file(u->path, u->name, forced);
        else r = imp_.import_disc_set(lib_.paths().incoming() + "/set-" + u->set, u->set, forced);
        imp_.go_on = nullptr;
    }
    // The sheet may simply arrive before its tracks.
    if (!u->set.empty() && r.error == "no_sheet") { r.status = ImportStatus::Staged; r.error.clear(); }
    json j{{"status", status_name(r.status)}, {"error", r.error}, {"game", r.game_id}, {"missing", r.missing}, {"candidates", json::array()}};
    for (auto p : r.candidates) j["candidates"].push_back({{"key", info(p).key}, {"name", info(p).name}});
    if (r.status != ImportStatus::NeedsPlatform) {
        std::lock_guard lk(mutex_);
        if (r.status != ImportStatus::Staged) {
            results_.push_back(r);
            if (u->set.empty()) remove_tree(u->path);
            else {
                remove_tree(lib_.paths().incoming() + "/set-" + u->set);
                std::erase_if(uploads_, [&](auto &e) { return e.second->set == u->set; });
            }
        }
        uploads_.erase(u->id);
    }
    return dump(j);
}

std::string WebServer::state_json() {
    json j{{"free", cfg_.free_space ? cfg_.free_space() : 0}, {"games", json::array()}, {"uploads", json::array()}, {"platforms", json::array()}};
    for (auto &g : lib_.all())
        j["games"].push_back({{"id", g.id}, {"title", g.title}, {"platform", info(g.platform).name}, {"short", info(g.platform).short_name}, {"size", g.size}, {"genre", g.genre},
                              {"developer", g.developer}, {"publisher", g.publisher}, {"description", g.description}, {"year", g.year}, {"players", g.players},
                              {"cover", !g.cover.empty()}, {"native", g.native()}, {"playable", g.native() || *info(g.platform).core}});
    for (auto &u : uploads()) j["uploads"].push_back({{"id", u.id}, {"name", u.name}, {"size", u.size}, {"received", u.received}});
    for (auto &p : all_platforms()) if (p.id != Platform::Unknown) j["platforms"].push_back({{"key", p.key}, {"name", p.name}, {"playable", p.support != Support::Recognised}});
    return dump(j);
}

std::vector<UploadInfo> WebServer::uploads() const {
    std::lock_guard lk(mutex_);
    std::vector<UploadInfo> r;
    for (auto &[id, u] : uploads_) r.push_back({id, u->name, u->size, u->received, u->active ? u->speed.load() : 0, u->active});
    return r;
}
bool WebServer::busy() const { return active_ > 0; }
std::vector<ImportResult> WebServer::take_results() { std::lock_guard lk(mutex_); return std::exchange(results_, {}); }

}
