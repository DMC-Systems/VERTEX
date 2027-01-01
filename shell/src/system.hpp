// SPDX-License-Identifier: GPL-2.0-only
// Everything the shell needs from the machine it runs on. platform/switch
// implements it on Horizon, platform/host with sample data for tests.
#pragma once
#include <vertex/library.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vertex {

struct User { std::string id, name; };

struct Status {
    int hour = 0, minute = 0, weekday = 0, day = 1, month = 1, year = 2026;
    bool online = false; int wifi_bars = 0; bool wired = false; std::string ip;
    bool wireless_enabled = true, bluetooth = true;
    int battery = 100; bool charging = false, docked = false;
    float brightness = .5f, volume = .5f; bool auto_brightness = false;
    float temperature = 0;                 // 0: unknown
};

struct Controller { std::string name; int battery = -1; bool charging = false; };

struct SystemInfo { std::string firmware, atmosphere, nickname, region, timezone; bool emummc = false; };

struct Storage { uint64_t sd_free = 0, sd_total = 0, user_free = 0, user_total = 0; };

// A screenshot or video of the Horizon album.
struct Capture { std::string id; bool video = false; uint64_t title_id = 0, size = 0; std::string time /* YYYYMMDDhhmmss */, title, path /* own files only */; };

enum class Event { Home, GamesChanged, LaunchFailed, GameCardError, SdRemoved, Resumed };
enum class Power { Sleep = 1, Reboot = 2, Shutdown = 3, StockHomeMenu = 4 };
enum class External { NetConnect, AddUser, UserPage, Album, ButtonMapping, MiiEdit };

class System {
public:
    virtual ~System() = default;
    virtual bool cold_start() = 0;                         // first start after booting the console
    virtual std::string last_user() = 0;
    virtual bool german() = 0;
    virtual std::vector<uint8_t> fallback_font() { return {}; }
    virtual std::vector<User> users() = 0;
    virtual bool user_icon(const std::string &id, std::string &bytes) = 0;
    virtual std::vector<Game> native_games(const std::function<void(int, int)> &progress) = 0;
    virtual bool native_icon(uint64_t title_id, std::string &bytes) = 0;
    virtual bool native_stats(uint64_t title_id, const std::string &user, PlayStats &out) = 0;
    // Called from the shell and from the artwork thread.
    virtual std::vector<Capture> captures() { return {}; }
    virtual bool capture_image(const std::string &, bool /*full*/, std::string &) { return false; }   // JPEG or PNG
    virtual bool delete_capture(const std::string &) { return false; }
    virtual uint64_t suspended() = 0;                      // title id, kEmulator for an emulator, 0 when nothing is paused
    static constexpr uint64_t kEmulator = 1;
    virtual std::string launch_failure() { return ""; }      // code of the last failed start, if known
    virtual std::string suspended_arguments() { return ""; } // what the paused emulator was started with
    virtual Status status() = 0;
    virtual SystemInfo info() = 0;
    virtual Storage storage() = 0;
    virtual std::vector<Controller> controllers() = 0;
    virtual std::vector<Event> poll() = 0;

    // These hand control to something else. true: the shell must stop drawing.
    virtual bool launch_native(uint64_t title_id, const std::string &user, std::string &err) = 0;
    virtual bool launch_nro(const std::string &path, const std::string &argv, std::string &err) = 0;
    // Runs an emulator with the memory of a full application. Horizon only
    // starts installed titles that way, so the process of one of `hosts` is
    // borrowed. The title itself, its saves and its mods are not touched.
    // The first of these titles that Horizon would start now, 0 if none.
    virtual uint64_t usable_title(const std::vector<uint64_t> &titles) = 0;
    // With the memory of an application: in place of that title, or as an applet if it is 0.
    virtual bool launch_application(const std::string &path, const std::string &argv, uint64_t title, const std::string &user, bool wide, std::string &err) = 0;
    virtual bool resume() = 0;
    virtual bool close_suspended() = 0;
    virtual bool open(External e) = 0;
    virtual void pair_controllers() = 0;                   // shown above the shell
    virtual void power(Power p) = 0;

    virtual void set_brightness(float v) = 0;
    virtual void set_auto_brightness(bool on) = 0;
    virtual void set_volume(float v) = 0;
    virtual void set_wireless(bool on) = 0;
    virtual void keep_awake(bool on) = 0;
    virtual void report_healthy() = 0;
    virtual bool create_big_file(const std::string &path, uint64_t size) = 0;
    virtual bool http_get(const std::string &url, std::string &out, size_t limit) = 0;
    // Large file, straight to the card. progress(bytes): false cancels.
    virtual bool http_download(const std::string & /*url*/, const std::string & /*path*/, const std::function<bool(uint64_t)> & /*progress*/) { return false; }
    // Sound output: 48 kHz, 16 bit, stereo. The platform calls pull(samples, frames)
    // from its own thread until stop_audio() returns.
    virtual void start_audio(std::function<void(int16_t *, size_t)> /*pull*/) {}
    virtual void stop_audio() {}
};

}
