// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "audio.hpp"
#include "homebrew.hpp"
#include "icons.hpp"
#include "system.hpp"
#include "textures.hpp"
#include "ui.hpp"
#include <vertex/importer.hpp>
#include <vertex/launch.hpp>
#include <vertex/library.hpp>
#include <vertex/settings.hpp>
#include <vertex/update.hpp>
#include <vertex/webserver.hpp>
#include <boot_animation.hpp>
#include <atomic>
#include <functional>
#include <memory>
#include <set>

#ifndef VERTEX_VERSION
#define VERTEX_VERSION "0.1.0-dev"
#endif

namespace vertex {

enum class Screen { Boot, Login, Profiles, Home, Library, Details, Album, Store, Apps, Settings };
enum class StorePage { Install, Downloads, Updates, Homebrew, AddOns, Manage, Count };
enum class SettingsPage { General, Users, Personal, Network, Controllers, Display, Audio, Storage, Games, Count };

struct Row {
    enum Kind { Info, Action, Toggle, Slider } kind = Info;
    std::string label, value, note;
    std::function<void()> act;
    float slider = 0;
    std::function<void(float)> set;
    bool on = false;
    int group = 0;                         // rows of one group share a panel
    uint32_t swatch = 0;
};

struct Option { std::string label; std::function<void()> act; uint32_t icon = 0; bool danger = false; };
struct Dialog { std::string title, text; std::vector<Option> options; uint32_t icon = 0; };

class App {
public:
    App(System &sys, Gfx &gfx, Paths paths, std::string assets);
    ~App();
    bool start();
    // Draws one frame. false: the shell handed over control and is done.
    bool frame(const Input &in, double now, int x, int y, int w, int h, uint32_t fbo = 0);
    void stop();                           // joins every thread, saves

    // Used by the headless renderer.
    void go(Screen s);
    void test_details(const std::string &id);
    void test_store(StorePage p, bool server);
    void test_settings(SettingsPage p) { settings_page_ = p; go(Screen::Settings); }
    void test_control_center() { open_cc_ = true; }
    void test_capture(int i) { capture_ = i; }
    size_t test_album() const { return album_.size(); }
    std::vector<uint64_t> test_hosts() const { return host_titles(); }
    void test_power() { power_menu(); }
    void test_keyboard() { keyboard("Suche", "zel", [](const std::string &) {}); }
    void test_user(const std::string &id) { select_user(id); }
    const Audio &test_audio() const { return audio_; }
    bool loaded() const { return loaded_; }
    void test_release(const std::string &json) { if (auto r = newest_release(json, VERTEX_VERSION)) { release_ = *r; upd_ = Upd::Available; } }
    void test_install() { install_update(); }
    int test_update() const { return int(upd_.load()); }
    bool idle() { return loaded_ && !tex_.pending(); }
    Screen screen() const { return screen_; }
    Library &library() { return lib_; }

private:
    const char *L(const char *de, const char *en) const { return de_ ? de : en; }
    Color accent(float a = 1) const { return Color::hex(settings_.accent, a); }
    Color light(float a = 1) const { return accent().mix({1, 1, 1, 1}, .38f).alpha(a); }

    // start-up
    void load();
    void set_native();                     // applies the filter for internal games
    void refresh_stats();
    void requery();
    void cover_worker();
    void queue_covers();

    // building blocks
    void panel(Rect r, float rad = 26, float strength = 1);
    void focus_frame(Rect r, float rad, float t, float press = 0);
    bool button(std::string_view id, Rect r, std::string_view label, uint32_t icon, bool primary = false, bool danger = false, bool a_glyph = false);
    bool icon_button(std::string_view id, Rect r, uint32_t icon, bool on = false);
    bool side_item(std::string_view id, Rect r, std::string_view label, uint32_t icon, bool selected);
    void cover(const Game &g, Rect r, float rad, float alpha = 1, bool label = true, bool crop = false);
    void hero_art(const Game &g, Rect r, float rad, float art_size);
    std::string cover_key(const Game &g) const;
    std::string hero_key(const Game &g);
    void avatar(const std::string &user, float cx, float cy, float rad, float corner);
    void chip(float x, float y, std::string_view t, Color c);
    void toggle(float x, float cy, bool on, Id id);
    void hint_bar(const std::vector<std::pair<const char *, std::string>> &h);
    void key_glyph(std::string_view k, float cx, float cy, float rad);
    void rows(std::string_view id, Rect area, std::vector<Row> &r);
    void empty_state(Rect r, uint32_t icon, std::string_view title, std::string_view text);
    void logo(float cx, float cy, float w, float alpha = 1);
    void joycon(Rect r, bool left, float glow);

    void top_bar(int tab);
    void draw_boot(double now, int w, int h);
    void draw_login();
    void draw_profiles();
    void draw_home();
    void draw_library();
    void draw_details();
    void draw_store();
    void draw_store_install(Rect r);
    void draw_album();
    void draw_capture();
    void load_album();
    std::string capture_time(const Capture &c) const;
    std::string hidden_hint() const;
    void launch_failed();
    std::atomic<bool> start_failed_{false};
    std::string failed_;                   // game of the last start in place of a title
    void draw_apps();
    void draw_settings();
    void draw_control_center();
    void draw_dialogs();
    void draw_sheet();
    void draw_keyboard();
    void draw_toasts();
    void draw_screen(Screen s, double now, int w, int h);
    std::vector<Row> settings_rows(SettingsPage p);
    std::vector<Row> emulation_rows();

    // actions
    void select_user(const std::string &id);
    void play(const std::string &game_id);
    void do_play(const std::string &game_id, bool applet = false);
    bool close_running();
    void run_homebrew(const Homebrew &h);
    void leave(std::function<bool(std::string &)> fn, const std::string &art);
    void open_external(External e);
    void open_details(const std::string &id);
    void game_menu(const Game &g);
    void ask(Dialog d);
    void message(const std::string &title, const std::string &text);
    void keyboard(const std::string &title, const std::string &initial, std::function<void(const std::string &)> done);
    void toast(const std::string &text, uint32_t icon);
    void power_menu();
    void server(bool on);
    void save_settings();
    void screenshot();
    enum class Upd { None, Checking, Current, Unreachable, Available, Received, Downloading, Preparing, Ready, Failed };
    void check_update(bool quiet = false);
    void install_update();
    void run_checker(std::function<void()> work);
    void clean_update();
    std::string receive_package(const std::string &path);
    void draw_update(Rect r);
    std::string update_error(const std::string &code) const;
    void snd(int id) { if (settings_.sounds) audio_.tone(id); }
    void handle_events();
    void handle_imports();
    std::string import_text(const ImportResult &r) const;
    std::string play_time(uint64_t s) const;
    std::string when(int64_t t) const;
    std::string clock() const;

    System &sys_;
    Gfx &g_;
    Ui ui_;
    Textures tex_;
    Paths paths_;
    std::string assets_;
    Library lib_;
    GameDb db_;
    Importer importer_;
    std::unique_ptr<WebServer> web_;
    std::string index_html_;
    std::unique_ptr<Profile> profile_;
    Settings settings_;
    boot::BootAnimation boot_;
    bool boot_ok_ = false, de_ = true;
    Texture logo_;
    Audio audio_;
    bool quiet_ = false;                        // the console is about to restart

    std::thread loader_, covers_, checker_;
    std::atomic<float> progress_{0};
    std::atomic<bool> loaded_{false}, quit_{false}, native_dirty_{false};
    std::mutex cover_m_, box_m_;
    std::condition_variable cover_cv_;
    std::vector<Game> cover_todo_;
    std::set<std::string> cover_tried_;
    std::vector<std::string> fresh_covers_;     // from the worker, texture keys to reload
    std::atomic<Upd> upd_{Upd::None};           // written by the checker and the web server thread
    std::atomic<float> upd_progress_{0};
    std::atomic<bool> upd_news_{false}, upd_cancel_{false};
    Release release_;                           // guarded by box_m_; no url: the package is on the card
    std::string upd_error_;
    bool upd_checked_ = false; double reboot_at_ = 0;

    Screen screen_ = Screen::Boot, back_ = Screen::Home;
    float enter_ = 1, dt_ = 0;
    double last_ = -1, now_ = 0;
    std::vector<User> users_;
    std::string user_;                          // profile id, "guest" for the guest mode
    std::vector<Homebrew> homebrew_;
    uint64_t suspended_ = 0;
    std::string suspended_game_;                // library id of a paused emulator game, "" if unknown
    std::string return_user_;                   // profile of the session that just ended
    bool running(const Game &g) const { return suspended_ && (g.native() ? g.title_id == suspended_ : g.id == suspended_game_); }
    std::vector<uint64_t> host_titles() const;
    Status st_; Storage storage_; SystemInfo info_; std::vector<Controller> pads_;
    double save_at_ = 0;                        // a slider moved: write the settings once it rests
    double next_status_ = 0, next_slow_ = 0;
    uint64_t seen_rev_ = 0;
    std::vector<Game> recent_, games_, native_all_;
    std::vector<Capture> captures_, album_;     // everything, and what the filter shows
    int album_filter_ = 0, capture_ = -1;       // capture_: shown full screen
    std::string hero_id_, game_id_, search_;
    int vendor_ = 0;
    SortBy sort_ = SortBy::Recent;
    StorePage store_page_ = StorePage::Install;
    SettingsPage settings_page_ = SettingsPage::General;
    std::vector<ImportResult> import_log_;
    std::map<std::string, bool> hero_exists_;

    bool cc_ = false, open_cc_ = false, shot_ = false;
    std::vector<Dialog> dialogs_;
    bool sheet_ = false; std::string sheet_title_; std::function<std::vector<Row>()> sheet_rows_;
    struct { bool open = false, upper = false, symbols = false; std::string title, text; std::function<void(const std::string &)> done; } kb_;
    struct Toast { std::string text; uint32_t icon; float t; };
    std::vector<Toast> toasts_;
    struct { bool active = false; float t = 0; std::function<bool(std::string &)> fn; std::string art; } leave_;
    int good_frames_ = 0;
    bool healthy_ = false, awake_ = false;
};

}
