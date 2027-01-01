// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "../../src/system.hpp"
#include <switch.h>
#include <ul/smi/smi_Protocol.hpp>
#include <atomic>
#include <mutex>

namespace vertex {

class SwitchSystem : public System {
public:
    SwitchSystem(ul::smi::MenuStartMode mode, const ul::smi::SystemStatus &st) : mode_(mode), st_(st) {}
    void init();
    void cancel_network();                 // unblocks workers before the exit
    void on_message(const ul::smi::MenuMessageContext &m);

    bool cold_start() override { return mode_ == ul::smi::MenuStartMode::StartupMenu || mode_ == ul::smi::MenuStartMode::StartupMenuPostBoot; }
    std::string last_user() override;
    bool german() override;
    std::vector<uint8_t> fallback_font() override;
    std::vector<User> users() override;
    bool user_icon(const std::string &id, std::string &bytes) override;
    std::vector<Game> native_games(const std::function<void(int, int)> &progress) override;
    bool native_icon(uint64_t title_id, std::string &bytes) override;
    bool native_stats(uint64_t title_id, const std::string &user, PlayStats &out) override;
    std::vector<Capture> captures() override;
    bool capture_image(const std::string &id, bool full, std::string &bytes) override;
    bool delete_capture(const std::string &id) override;
    uint64_t suspended() override { return suspended_; }
    Status status() override;
    SystemInfo info() override;
    Storage storage() override;
    std::vector<Controller> controllers() override;
    std::vector<Event> poll() override;
    bool launch_native(uint64_t title_id, const std::string &user, std::string &err) override;
    bool launch_nro(const std::string &path, const std::string &argv, std::string &err) override;
    uint64_t usable_title(const std::vector<uint64_t> &titles) override;
    bool launch_application(const std::string &path, const std::string &argv, uint64_t title, const std::string &user, bool wide, std::string &err) override;
    std::string launch_failure() override;
    std::string suspended_arguments() override { return st_.suspended_hb_target_ipt.IsValid() ? st_.suspended_hb_target_ipt.nro_argv : ""; }
    bool resume() override;
    bool close_suspended() override;
    bool open(External e) override;
    void pair_controllers() override;
    void power(Power p) override;
    void set_brightness(float v) override;
    void set_auto_brightness(bool on) override;
    void set_volume(float v) override;
    void set_wireless(bool on) override;
    void keep_awake(bool on) override;
    void report_healthy() override;
    bool create_big_file(const std::string &path, uint64_t size) override;
    bool http_get(const std::string &url, std::string &out, size_t limit) override;
    bool http_download(const std::string &url, const std::string &path, const std::function<bool(uint64_t)> &progress) override;
    void start_audio(std::function<void(int16_t *, size_t)> pull) override;
    void stop_audio() override;

private:
    ul::smi::MenuStartMode mode_;
    ul::smi::SystemStatus st_;
    uint64_t suspended_ = 0;
    std::mutex m_, control_m_, caps_m_;
    std::vector<Event> events_;
    static void audio_thread(void *self);
    std::function<void(int16_t *, size_t)> pull_;
    Thread audio_t_{};
    std::atomic<bool> audio_run_{false};
    bool lbl_ = false, audctl_ = false, ts_ = false, pdm_ = false, caps_ = false;
};

}
