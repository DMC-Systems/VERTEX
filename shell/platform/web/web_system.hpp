// SPDX-License-Identifier: GPL-2.0-only
// The machine behind the browser version: the sample data of MockSystem plus
// everything that has to react when somebody really uses it.
#pragma once
#include "../host/mock_system.hpp"
#include <vertex/library.hpp>
#include <algorithm>
#include <emscripten.h>

namespace vertex {

// What the page shows after the shell handed over control.
struct Handover { std::string kind, title, art, detail; };

class WebSystem : public MockSystem {
public:
    struct Sample { uint64_t id; const char *title, *publisher, *version; int dlc; float size_gb; int hours, launches, days; };
    std::string assets;
    Handover away;
    int power_request = 0;
    bool wireless = true, pair_request = false, auto_light = false;
    float light = 1, vol = .6f;

    void init(const std::string &asset_dir, bool german) {
        assets = asset_dir; de = german; user = list[0].id;
        static const Sample s[] = {
            {0x0100000000010000, "Nova Kart Deluxe", "Beispiel Studio", "3.0.4", 2, 6.8f, 128, 211, 0},
            {0x0100000000020000, "Chronicles of the Wild Horizon", "Beispiel Studio", "1.6.0", 1, 14.4f, 86, 64, 1},
            {0x0100000000030000, "Metro Drift", "Beispiel Studio", "1.0.1", 0, 3.2f, 12, 19, 3},
            {0x0100000000040000, "Starfall Odyssey", "Beispiel Studio", "2.1.0", 0, 9.7f, 0, 0, 0}};
        for (auto &x : s) {
            Game g; g.platform = Platform::Switch; g.title_id = x.id;
            char b[32]; snprintf(b, sizeof b, "sw-%016llx", static_cast<unsigned long long>(x.id));
            g.id = b; g.title = x.title; g.publisher = x.publisher; g.version = x.version; g.dlc_count = x.dlc; g.size = uint64_t(x.size_gb * float(1u << 30));
            native.push_back(g);
            if (x.launches) stats_[x.id] = {int64_t(time(nullptr)) - x.days * 86400 - 600, uint64_t(x.hours) * 3600, uint32_t(x.launches), false};
        }
        sample_captures(native);
    }
    // Horizon keeps the play time of native games; here it is counted while the
    // stand-in for the game is on screen.
    void back() {
        if (playing_) { auto &s = stats_[playing_]; int64_t now = time(nullptr); s.seconds += uint64_t(std::max<int64_t>(0, now - since_)); s.last_played = now; playing_ = 0; }
        away = {};
    }

    bool native_icon(uint64_t id, std::string &b) override { return read_file(art_path(id), b); }
    bool native_stats(uint64_t id, const std::string &u, PlayStats &s) override {
        user = u;                               // the shell asks for the profile in use
        if (u != list[0].id) return false;      // only the first profile has played
        auto it = stats_.find(id); if (it == stats_.end()) return false;
        s = it->second; return true;
    }
    Status status() override {
        Status s; time_t n = time(nullptr); tm t = *localtime(&n);
        s.hour = t.tm_hour; s.minute = t.tm_min; s.weekday = t.tm_wday; s.day = t.tm_mday; s.month = t.tm_mon + 1; s.year = t.tm_year + 1900;
        s.wireless_enabled = wireless; s.bluetooth = wireless; s.online = wireless; s.wifi_bars = wireless ? 3 : 0; if (wireless) s.ip = "192.168.178.42";
        s.battery = 92; s.brightness = light; s.auto_brightness = auto_light; s.volume = vol; s.temperature = 43;
        return s;
    }
    bool launch_native(uint64_t id, const std::string &u, std::string &) override {
        user = u; paused = id; start(id);
        return true;
    }
    bool resume() override { start(paused); return true; }
    uint64_t usable_title(const std::vector<uint64_t> &t) override { return t.empty() ? 0 : t[0]; }
    bool launch_application(const std::string &nro, const std::string &argv, uint64_t, const std::string &, bool, std::string &err) override { return launch_nro(nro, argv, err); }
    bool launch_nro(const std::string &nro, const std::string &argv, std::string &) override {
        // argv: "<core>" -c "<config>" "<rom>"
        auto e = argv.rfind('"'), b = argv.rfind('"', e - 1);
        auto rom = argv.substr(b + 1, e - b - 1);
        std::string cfg; if (auto p = argv.find("-c \""); p != argv.npos) read_file(argv.substr(p + 4, argv.find('"', p + 4) - p - 4), cfg);
        if (auto p = cfg.find("/saves/"); p != cfg.npos && cfg.compare(p + 7, 6, "guest/") == 0) user.clear();
        paused = 0;                             // one application at a time
        away = {"emulator", display_title(rom), "", basename(nro)};
        return true;
    }
    bool open(External e) override {
        static const char *n[] = {"net", "adduser", "users", "album", "buttons", "mii"};
        away = {"system", n[int(e)], "", ""};
        return true;
    }
    void pair_controllers() override { pair_request = true; }
    void power(Power p) override { power_request = int(p); }
    void set_brightness(float v) override { light = v; }
    void set_auto_brightness(bool on) override { auto_light = on; }
    void set_volume(float v) override { vol = v; }
    void set_wireless(bool on) override { wireless = on; }
    void start_audio(std::function<void(int16_t *, size_t)> f) override { pull = std::move(f); }
    void stop_audio() override { pull = nullptr; }
    std::function<void(int16_t *, size_t)> pull;

private:
    std::string art_path(uint64_t id) const { char n[40]; snprintf(n, sizeof n, "/art/%016llx.jpg", static_cast<unsigned long long>(id)); return assets + n; }
    void start(uint64_t id) {
        auto it = std::find_if(native.begin(), native.end(), [&](auto &g) { return g.title_id == id; });
        away = {"game", it == native.end() ? "" : it->title, art_path(id), ""};
        auto &s = stats_[id]; if (!playing_) s.launches++;
        playing_ = id; since_ = time(nullptr);
    }
    std::map<uint64_t, PlayStats> stats_;
    uint64_t playing_ = 0; int64_t since_ = 0;
};

}
