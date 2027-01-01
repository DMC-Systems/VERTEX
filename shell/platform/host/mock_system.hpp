// SPDX-License-Identifier: GPL-2.0-only
// Sample machine for the headless renderer and the shell tests.
#pragma once
#include "../../src/system.hpp"
#include <vertex/util.hpp>
#include <ctime>

namespace vertex {

class MockSystem : public System {
public:
    bool cold = true, de = true, launch_ok = true;
    uint64_t paused = 0;
    std::string user, art_dir, last_launch, last_argv;
    std::vector<Event> events;
    std::vector<Power> powers;
    int healthy = 0;
    std::function<void(int16_t *, size_t)> pull;
    std::vector<Game> native;
    std::vector<User> list{{"00000000000000000000000000000001", "Darwin"}, {"00000000000000000000000000000002", "Mucki"}, {"00000000000000000000000000000003", "Familie"}};
    std::string last_url, http_body; bool http_ok = false;

    bool cold_start() override { return cold; }
    std::string last_user() override { return user; }
    bool german() override { return de; }
    std::vector<User> users() override { return list; }
    bool user_icon(const std::string &, std::string &) override { return false; }
    std::vector<Game> native_games(const std::function<void(int, int)> &p) override { p(1, 1); return native; }
    bool native_icon(uint64_t id, std::string &b) override { char n[40]; snprintf(n, sizeof n, "/%016llx.png", static_cast<unsigned long long>(id)); return read_file(art_dir + n, b); }
    std::vector<Capture> shots;
    std::vector<Capture> captures() override { return shots; }
    bool capture_image(const std::string &id, bool, std::string &b) override { for (auto &c : shots) if (c.id == id) return native_icon(c.title_id, b); return false; }
    bool delete_capture(const std::string &id) override { return std::erase_if(shots, [&](auto &c) { return c.id == id; }) > 0; }
    void sample_captures(const std::vector<Game> &g) { for (size_t i = 0; i < 7 && !g.empty(); i++) { char t[20]; snprintf(t, sizeof t, "202612%02d%02d4210", int(30 - i * 3), int(20 - i)); shots.push_back({"s" + std::to_string(i), i % 3 == 1, g[i % g.size()].title_id, (i % 3 == 1 ? 31ull << 20 : 312ull << 10), t, "", ""}); } }
    bool native_stats(uint64_t id, const std::string &, PlayStats &s) override { if (!(id & 0x10000)) return false; s = {int64_t(time(nullptr)) - 86400, 42 * 3600, 37, false}; return true; }
    uint64_t suspended() override { return paused; }
    Status status() override {
        Status s; s.hour = 18; s.minute = 42; s.weekday = 3; s.day = 31; s.month = 12; s.year = 2026; s.online = true; s.wifi_bars = 3; s.ip = ip; s.battery = 92; s.brightness = .8f; s.volume = .63f; s.temperature = 43; return s;
    }
    std::string ip = "127.0.0.1";
    SystemInfo info() override { return {"22.5.0", "1.11.2", "Switch", de ? "Europa" : "Europe", "Europe/Berlin", true}; }
    Storage storage() override { return {183ull << 30, 238ull << 30, 21ull << 30, 26ull << 30}; }
    std::vector<Controller> controllers() override { return {{"Joy-Con (L)", 80, false}, {"Joy-Con (R)", 75, false}}; }
    std::vector<Event> poll() override { auto e = events; events.clear(); return e; }
    bool launch_native(uint64_t id, const std::string &u, std::string &err) override { last_launch = std::to_string(id); last_argv = u; if (!launch_ok) err = "mock"; return launch_ok; }
    bool launch_nro(const std::string &p, const std::string &a, std::string &err) override { last_launch = p; last_argv = a; if (!launch_ok) err = "mock"; return launch_ok; }
    std::vector<uint64_t> last_hosts; uint64_t last_title = 0; bool titles_ok = true; std::string last_host_user, paused_args;
    uint64_t usable_title(const std::vector<uint64_t> &h) override { last_hosts = h; return titles_ok && !h.empty() ? h[0] : 0; }
    bool launch_application(const std::string &p, const std::string &a, uint64_t h, const std::string &u, bool, std::string &err) override { last_launch = "app:" + p; last_argv = a; last_title = h; last_host_user = u; if (!launch_ok) err = "mock"; return launch_ok; }
    std::string suspended_arguments() override { return paused_args; }
    bool resume() override { last_launch = "resume"; return true; }
    bool close_suspended() override { paused = 0; return true; }
    bool open(External e) override { last_launch = "external" + std::to_string(int(e)); return true; }
    void pair_controllers() override {}
    void power(Power p) override { powers.push_back(p); }
    void set_brightness(float) override {}
    void set_auto_brightness(bool) override {}
    void set_volume(float) override {}
    void set_wireless(bool) override {}
    void keep_awake(bool) override {}
    void report_healthy() override { healthy++; }
    bool create_big_file(const std::string &, uint64_t) override { return false; }
    bool http_get(const std::string &url, std::string &out, size_t) override { last_url = url; out = http_body; return http_ok; }
    std::string download;                                  // file served by http_download
    bool http_download(const std::string &url, const std::string &path, const std::function<bool(uint64_t)> &p) override { last_url = url; std::string b; return read_file(download, b, 1u << 30) && p(b.size() / 2) && write_file_atomic(path, b) && p(b.size()); }
    void start_audio(std::function<void(int16_t *, size_t)> f) override { pull = std::move(f); }
    void stop_audio() override { pull = nullptr; }
};

}
