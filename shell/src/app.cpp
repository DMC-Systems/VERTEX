// SPDX-License-Identifier: GPL-2.0-only
// Shell logic: start-up, input routing, launching and background work.
#include "app.hpp"
#include <vertex/util.hpp>
#include <json.hpp>
#include <stb_image.h>
#include <stb_image_write.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <sys/stat.h>

namespace vertex {

App::App(System &sys, Gfx &gfx, Paths paths, std::string assets)
    : sys_(sys), g_(gfx), paths_(paths), assets_(std::move(assets)), lib_(paths), importer_(lib_, db_) {}

App::~App() { stop(); }

bool App::start() {
    paths_.create();
    settings_.load(paths_);
    de_ = settings_.language == "de" || (settings_.language == "auto" && sys_.german());
    st_ = sys_.status();
    std::string png;
    if (read_file(assets_ + "/logo.png", png)) {
        int w, h, n;
        if (auto *px = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(png.data()), int(png.size()), &w, &h, &n, 4)) { logo_ = g_.upload(px, w, h, true); stbi_image_free(px); }
    }
    if (sys_.cold_start() && settings_.boot_animation)
        boot_ok_ = boot_.init((assets_ + "/boot").c_str(), de_ ? boot::Language::German : boot::Language::English);
    if (boot_ok_ && settings_.boot_sound) audio_.load_boot(assets_ + "/audio");
    sys_.start_audio([this](int16_t *p, size_t n) { audio_.render(p, n); });
    tex_.start(&g_, [this](const std::string &key, std::string &bytes) {
        auto c = key.find(':');
        auto kind = key.substr(0, c), v = key.substr(c + 1);
        if (kind == "file") return read_file(v, bytes, 24u << 20);
        if (kind == "native") return sys_.native_icon(strtoull(v.c_str(), nullptr, 16), bytes);
        if (kind == "nro") return homebrew_icon(v, bytes);
        if (kind == "thumb" || kind == "capture") return v[0] == '/' || v.find(":/") != v.npos ? read_file(v, bytes, 24u << 20) : sys_.capture_image(v, kind == "capture", bytes);
        if (kind == "user") return sys_.user_icon(v, bytes);
        return false;
    });
#ifdef VERTEX_SINGLE_THREAD
    load();
#else
    loader_ = std::thread([this] { load(); });
#endif
    return true;
}

void App::load() {
    progress_ = .05f;
    // After a game the music goes on with another part of the piece.
    audio_.load_music(assets_ + "/audio", sys_.cold_start() ? 0 : int(time(nullptr) % Audio::kSections));
    users_ = sys_.users();
    info_ = sys_.info();
    storage_ = sys_.storage();
    progress_ = .15f;
    db_.open(assets_ + "/games.vxdb");
    read_file(assets_ + "/web/index.html", index_html_, 4u << 20);
    lib_.load();
    progress_ = .30f;
    native_all_ = sys_.native_games([this](int i, int n) { progress_ = .30f + .45f * float(i) / float(std::max(1, n)); });
    progress_ = .75f;
    homebrew_ = scan_homebrew(paths_.root.substr(0, paths_.root.rfind('/')) + "/switch");
    suspended_ = sys_.suspended();
    if (suspended_ == System::kEmulator) {
        auto args = sys_.suspended_arguments();
        for (auto &g : lib_.all()) if (!g.native() && args.find("\"" + paths_.games() + "/" + g.file + "\"") != args.npos) suspended_game_ = g.id;
    }
    set_native();
    // A package that was sent but not installed yet.
    if (auto i = read_package(package_path(paths_))) {
        if (compare_versions(i->version, VERTEX_VERSION) > 0) { release_ = {*i, "", ""}; upd_ = Upd::Received; }
        else remove_tree(package_path(paths_));
    }
    // An emulator session ended by coming back here.
    if (auto s = take_session(paths_)) {
        return_user_ = s->profile;
        if (s->full) failed_ = s->game;
        Profile p(paths_, s->profile);
        p.load();
        auto &t = p.stats(s->game);
        int64_t now = time(nullptr);
        if (now > s->started) t.seconds += uint64_t(now - s->started);
        t.last_played = now;
        p.save();
    }
    importer_.on_added = [this](const Game &g) { { std::lock_guard l(cover_m_); cover_todo_.push_back(g); } cover_cv_.notify_one(); };
#ifndef VERTEX_SINGLE_THREAD
    covers_ = std::thread([this] { cover_worker(); });
#endif
    progress_ = .85f;
    loaded_ = true;
}

void App::stop() {
    quit_ = true;
    sys_.stop_audio();
    cover_cv_.notify_all();
    for (auto *t : {&loader_, &covers_, &checker_}) if (t->joinable()) t->join();
    if (save_at_ > 0) save_settings();
    if (web_) web_->stop();
    web_.reset();
    if (profile_) profile_->save();
    if (!logo_) return;
    tex_.stop();
    if (boot_ok_) { boot_.shutdown(); boot_ok_ = false; }
    g_.destroy(logo_);
}

// Games on the console storage stay installed and untouched, they are only
// left out. A game that is open right now must stay reachable.
void App::set_native() {
    auto v = native_all_;
    std::erase_if(v, [this](auto &g) { return g.missing && g.title_id != suspended_; });
    if (!settings_.show_internal_games) std::erase_if(v, [this](auto &g) { return g.internal && g.title_id != suspended_; });
    lib_.set_native_games(std::move(v));
}

std::string App::hidden_hint() const {
    auto n = std::count_if(native_all_.begin(), native_all_.end(), [this](auto &g) { return g.internal && !g.missing && g.title_id != suspended_; });
    if (!n || settings_.show_internal_games) return "";
    return de_ ? std::to_string(n) + (n == 1 ? " Spiel" : " Spiele") + " vom internen Speicher ausgeblendet" : std::to_string(n) + (n == 1 ? " game" : " games") + " on the internal storage hidden";
}

void App::load_album() {
    captures_ = sys_.captures();
    for (auto &c : captures_) { auto it = std::find_if(native_all_.begin(), native_all_.end(), [&](auto &g) { return g.title_id == c.title_id; }); if (it != native_all_.end()) c.title = it->title; }
    // VERTEX and the emulators write here.
    auto dir = paths_.root + "/screenshots";
    for (auto &n : list_dir(dir)) {
        auto l = lower(n);
        if (!l.ends_with(".jpg") && !l.ends_with(".png")) continue;
        Capture c; c.id = c.path = dir + "/" + n;
        struct stat st{};
        if (stat(c.path.c_str(), &st) || !S_ISREG(st.st_mode)) continue;
        c.size = uint64_t(st.st_size);
        time_t t = st.st_mtime; tm b = *localtime(&t); char d[80];
        snprintf(d, sizeof d, "%04d%02d%02d%02d%02d%02d", b.tm_year + 1900, b.tm_mon + 1, b.tm_mday, b.tm_hour, b.tm_min, b.tm_sec);
        c.time = d;
        // RetroArch: <game>-YYMMDD-hhmmss.png
        c.title = n.substr(0, n.size() - 4);
        if (c.title.starts_with("VERTEX_")) c.title = "VERTEX";
        else if (auto s = c.title.size(); s > 14 && c.title[s - 7] == '-' && c.title[s - 14] == '-') c.title.resize(s - 14);
        captures_.push_back(std::move(c));
    }
    std::stable_sort(captures_.begin(), captures_.end(), [](auto &a, auto &b) { return a.time > b.time; });
    album_.clear();
    for (auto &c : captures_) if (!album_filter_ || c.video == (album_filter_ == 2)) album_.push_back(c);
    if (capture_ >= int(album_.size())) capture_ = int(album_.size()) - 1;
}

std::string App::capture_time(const Capture &c) const {
    auto &t = c.time; if (t.size() < 12) return "";
    auto y = t.substr(0, 4), m = t.substr(4, 2), d = t.substr(6, 2), h = t.substr(8, 2) + ":" + t.substr(10, 2);
    return (de_ ? d + "." + m + "." + y : m + "/" + d + "/" + y) + "  " + h;
}

void App::refresh_stats() {
    if (!profile_ || user_ == "guest") return;
    for (auto &g : lib_.all()) if (g.native()) { PlayStats s; if (sys_.native_stats(g.title_id, user_, s)) { auto &t = profile_->stats(g.id); t.last_played = s.last_played; t.seconds = s.seconds; t.launches = s.launches; } }
}

void App::requery() {
    seen_rev_ = lib_.revision();
    static const std::map<std::string, PlayStats> none;
    auto &stats = profile_ ? profile_->all() : none;
    recent_ = lib_.query({}, stats);
    if (suspended_) if (auto it = std::find_if(recent_.begin(), recent_.end(), [&](auto &g) { return running(g); }); it != recent_.end()) std::rotate(recent_.begin(), it, it + 1);
    static const char *vendors[] = {"", "", "Switch", "Nintendo", "PlayStation", "Sega", "Arcade", "*"};
    Query q;
    q.search = search_; q.sort = sort_; q.favorites_only = vendor_ == 1;
    if (vendor_ >= 2 && vendor_ < 7) q.vendor = vendors[vendor_];
    games_ = lib_.query(q, stats);
    if (vendor_ == 7) std::erase_if(games_, [](auto &g) { std::string v = info(g.platform).vendor; return v == "Switch" || v == "Nintendo" || v == "PlayStation" || v == "Sega" || v == "Arcade"; });
}

void App::queue_covers() {
    if (!settings_.online_metadata) return;
    { std::lock_guard l(cover_m_); for (auto &g : lib_.all()) if (!g.native() && g.cover.empty()) cover_todo_.push_back(g); }
    cover_cv_.notify_one();
}

// Box art from the libretro thumbnail project, by verified game name.
void App::cover_worker() {
    for (;;) {
        Game g;
        {
            std::unique_lock l(cover_m_);
            cover_cv_.wait(l, [&] { return quit_ || !cover_todo_.empty(); });
            if (quit_) return;
            g = cover_todo_.back(); cover_todo_.pop_back();
            if (!settings_.online_metadata || g.region_name.empty() || !*info(g.platform).thumbnails || !cover_tried_.insert(g.id).second) continue;
        }
        try {
        std::string name = g.region_name, sys = info(g.platform).thumbnails, url = "https://raw.githubusercontent.com/libretro-thumbnails/", png;
        for (auto &c : name) if (std::string_view("&*/:`<>?\\|\"").find(c) != std::string_view::npos) c = '_';
        for (auto &c : sys) if (c == ' ') c = '_';
        auto enc = [](const std::string &s) { std::string o; char b[4]; for (unsigned char c : s) if (isalnum(c) || strchr("-_.~", c)) o += char(c); else { snprintf(b, sizeof b, "%%%02X", c); o += b; } return o; };
        url += enc(sys) + "/master/Named_Boxarts/";
        bool ok = sys_.http_get(url + enc(name) + ".png", png, 8u << 20);
        // Links inside the repository are delivered as a short text file.
        if (ok && png.size() < 300 && png.ends_with(".png") && png.find('/') == png.npos) { auto to = png; ok = sys_.http_get(url + enc(to), png, 8u << 20); }
        if (!ok || png.compare(0, 4, "\x89PNG") || quit_) continue;
        auto cur = lib_.find(g.id);
        if (!cur || !cur->cover.empty()) continue;
        cur->cover = g.id + ".png";
        if (write_file_atomic(paths_.covers() + "/" + cur->cover, png)) { lib_.upsert(*cur); std::lock_guard l(box_m_); fresh_covers_.push_back("file:" + paths_.covers() + "/" + cur->cover); }
        } catch (const std::exception &) {}     // no cover is better than no menu
    }
}

void App::select_user(const std::string &id) {
    if (profile_) profile_->save();
    user_ = id;
    profile_ = std::make_unique<Profile>(paths_, id);
    profile_->load();
    refresh_stats();
    requery();
    hero_id_ = recent_.empty() ? "" : recent_[0].id;
}

void App::go(Screen s) {
    if (s == Screen::Details && screen_ != Screen::Details) back_ = screen_;
    screen_ = s;
    enter_ = 0;
    ui_.new_screen();
    if (profile_) requery();
    capture_ = -1;
    if (s == Screen::Album) load_album();
    if (s == Screen::Store || s == Screen::Settings) storage_ = sys_.storage();
}

void App::open_details(const std::string &id) { game_id_ = id; go(Screen::Details); }
void App::test_details(const std::string &id) { open_details(id); }
void App::test_store(StorePage p, bool on) { store_page_ = p; go(Screen::Store); if (on) server(true); }

void App::save_settings() {
    save_at_ = 0;
    settings_.save(paths_);
    de_ = settings_.language == "de" || (settings_.language == "auto" && sys_.german());
}

void App::ask(Dialog d) { dialogs_.push_back(std::move(d)); ui_.clear_focus(30 + int(dialogs_.size())); }
void App::message(const std::string &t, const std::string &x) { ask({t, x, {{"OK", nullptr, 0, false}}, icon::info_}); }
void App::toast(const std::string &t, uint32_t i) { toasts_.push_back({t, i, 0}); snd(3); if (toasts_.size() > 4) toasts_.erase(toasts_.begin()); }
void App::keyboard(const std::string &t, const std::string &init, std::function<void(const std::string &)> done) {
    kb_ = {}; kb_.open = true; kb_.title = t; kb_.text = init; kb_.done = std::move(done);
    ui_.clear_focus(25);
}

// ---- launching ---------------------------------------------------------

void App::leave(std::function<bool(std::string &)> fn, const std::string &art) {
    if (leave_.active) return;
    leave_ = {true, 0, std::move(fn), art};
    snd(1);
}

void App::play(const std::string &id) {
    auto g = lib_.find(id);
    if (!g) return;
    if (web_ && web_->busy()) {
        ask({L("Übertragung läuft", "Transfer in progress"), L("Beim Starten eines Spiels beendet VERTEX den Server. Die laufende Datei muss danach neu übertragen werden.", "Starting a game stops the server. The current file has to be sent again afterwards."),
             {{L("Trotzdem starten", "Start anyway"), [this, id] { do_play(id); }, icon::play_, false}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::circle_alert_});
        return;
    }
    do_play(id);
}

// Installed titles whose process can carry an emulator, best first. DMC
// EXPANSION and other mods hang on Mario Kart 8 Deluxe, so it comes last.
std::vector<uint64_t> App::host_titles() const {
    auto v = native_all_;
    std::erase_if(v, [](auto &g) { return !g.launchable || g.missing; });
    auto rank = [](const Game &g) { return (g.title_id == 0x0100152000022000ull) * 4 + g.cartridge * 2 + g.has_update; };
    std::stable_sort(v.begin(), v.end(), [&](auto &a, auto &b) { return rank(a) < rank(b); });
    std::vector<uint64_t> r;
    for (auto &g : v) r.push_back(g.title_id);
    return r;
}

void App::do_play(const std::string &id, bool applet) {
    auto g = lib_.find(id);
    if (!g) return;
    if (running(*g)) {
        auto user = user_;
        leave([this, id, user, native = g->native()](std::string &) {
            if (!native) begin_session(paths_, {id, user, int64_t(time(nullptr))});
            if (sys_.resume()) return true;
            if (!native) take_session(paths_);
            return false;
        }, cover_key(*g));
        return;
    }
    if (g->native() && user_ == "guest") {
        ask({L("Profil nötig", "Profile required"), L("Switch-Spiele speichern in einem Benutzerprofil. Im Gastmodus würde VERTEX sonst fremde Spielstände verwenden.", "Switch games save to a user profile. In guest mode VERTEX would otherwise touch somebody else's saves."),
             {{L("Profil auswählen", "Choose profile"), [this] { go(Screen::Profiles); }, icon::user_, false}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::user_});
        return;
    }
    auto p = plan_launch(paths_, *g, settings_, user_);
    switch (p.error) {
    case LaunchError::None: break;
    case LaunchError::NotLaunchable: message(L("Start nicht möglich", "Cannot start"), L("Horizon meldet, dass diese Software gerade nicht startbar ist. Ist die Spielkarte eingelegt oder die Installation vollständig?", "Horizon reports that this title cannot start right now. Is the game card inserted and the installation complete?")); return;
    case LaunchError::NoCore: message(L("Noch nicht unterstützt", "Not supported yet"), p.detail + L(" wird erkannt und verwaltet, aber diese Version enthält noch keinen Emulator dafür.", " games are recognised and managed, but this release has no emulator for them yet.")); return;
    case LaunchError::CoreMissing: message(L("Emulator fehlt", "Emulator missing"), p.detail + L(" wurde nicht unter /vertex/cores gefunden. Kopiere das Core-Paket erneut auf die SD-Karte.", " was not found in /vertex/cores. Copy the core package to the SD card again.")); return;
    case LaunchError::RomMissing: message(L("Datei fehlt", "File missing"), p.detail); return;
    case LaunchError::BiosMissing: message(L("BIOS nötig", "BIOS required"), std::string(L("Für dieses System wird eine eigene BIOS-Datei unter /vertex/bios gebraucht. Eine davon genügt: ", "This system needs your own BIOS file in /vertex/bios. One of these is enough: ")) + p.detail); return;
    case LaunchError::WriteFailed: message(L("SD-Karte nicht beschreibbar", "SD card not writable"), L("Die Startkonfiguration konnte nicht geschrieben werden.", "The launch configuration could not be written.")); return;
    }
    // The big emulators run in place of an installed title, with its memory.
    bool full = p.application && !applet;
    auto hosts = full ? host_titles() : std::vector<uint64_t>{};
    std::string host_user = user_ != "guest" ? user_ : users_.empty() ? "" : users_[0].id;
    if (full && (hosts.empty() || host_user.empty())) {
        std::string why = L("Dieser Emulator braucht den Arbeitsspeicher eines richtigen Spiels. Horizon gibt ihn nur frei, wenn mindestens ein Switch-Spiel installiert ist oder eine Spielkarte steckt.", "This emulator needs the memory of a real game. Horizon only grants it if at least one Switch game is installed or a game card is inserted.");
        if (p.standalone) { message(L("Switch-Spiel nötig", "Switch game required"), why); return; }
        ask({L("Mit wenig Arbeitsspeicher starten?", "Start with little memory?"), why + L(" Ohne kann das Spiel abbrechen oder gar nicht starten.", " Without it the game may close or not start at all."),
             {{L("Trotzdem starten", "Start anyway"), [this, id] { do_play(id, true); }, icon::play_, false}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::circle_alert_});
        return;
    }
    if (suspended_ && (g->native() || full)) {
        std::string name;
        for (auto &x : lib_.all()) if (running(x)) name = x.title;
        if (name.empty()) name = suspended_ == System::kEmulator ? L("Ein Emulator", "An emulator") : L("Eine andere Software", "Another title");
        ask({L("Laufendes Spiel schließen?", "Close the running game?"), name + L(" ist noch geöffnet. Nicht gespeicherter Fortschritt geht verloren.", " is still open. Unsaved progress will be lost."),
             {{L("Schließen und starten", "Close and start"), [this, id] { if (close_running()) do_play(id); }, icon::play_, true}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::circle_alert_});
        return;
    }
    if (profile_ && !g->native()) { auto &s = profile_->stats(id); s.launches++; s.last_played = time(nullptr); profile_->save(); }
    auto user = user_;
    leave([this, p, id, user, full, hosts, host_user](std::string &err) {
        if (p.native) {
            if (sys_.launch_native(p.title_id, user, err)) return true;
            err = L("Horizon lässt dieses Spiel gerade nicht starten. Prüfe im originalen HOME-Menü, ob es dort startet. Code: ", "Horizon does not let this game start right now. Check in the original HOME menu whether it starts there. Code: ") + err;
            return false;
        }
        begin_session(paths_, {id, user, int64_t(time(nullptr)), full});
        if (full ? sys_.launch_application(p.nro, p.argv, hosts, host_user, p.wide, err) : sys_.launch_nro(p.nro, p.argv, err)) return true;
        take_session(paths_);
        return false;
    }, cover_key(*g));
}

void App::launch_failed() {
    auto g = lib_.find(failed_);
    std::string title = L("Spiel wurde beendet", "The game closed"), why = L("Die Software ließ sich nicht starten oder wurde unerwartet beendet.", "The software could not start or closed unexpectedly.");
    if (auto c = sys_.launch_failure(); !c.empty()) why += " (" + c + ")";
    if (!g) { message(title, why); return; }
    if (emulator(info(g->platform))) { message(title, why + L(" Dieser Emulator braucht ein installiertes Switch-Spiel, das sich selbst starten lässt.", " This emulator needs an installed Switch game that can start itself.")); return; }
    ask({title, why + L(" Dieser Emulator kann es auch mit wenig Arbeitsspeicher versuchen, ohne ein Switch-Spiel.", " This emulator can also try with little memory, without a Switch game."),
         {{L("Mit wenig Speicher starten", "Start with little memory"), [this, id = failed_] { do_play(id, true); }, icon::play_, false}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::circle_alert_});
}

bool App::close_running() {
    if (!sys_.close_suspended()) return false;
    suspended_ = 0;
    suspended_game_.clear();
    return true;
}

void App::run_homebrew(const Homebrew &h) {
    auto p = h.path;
    ask({h.name, L("Homebrew startet im Applet-Modus mit weniger Arbeitsspeicher. Mit der HOME-Taste kommst du zu VERTEX zurück.", "Homebrew starts in applet mode with less memory. The HOME button returns to VERTEX."),
         {{L("Starten", "Start"), [this, p] { leave([this, p](std::string &e) { return sys_.launch_nro(p, "\"" + p + "\"", e); }, "nro:" + p); }, icon::play_, false}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::code_});
}

void App::open_external(External e) {
    leave([this, e](std::string &err) { if (sys_.open(e)) return true; err = L("Das Systemfenster ließ sich nicht öffnen.", "The system screen could not be opened."); return false; }, "");
}

void App::power_menu() {
    auto p = [this](Power a) { return [this, a] { if (profile_) profile_->save(); if (web_) web_->stop(); quiet_ = a != Power::Sleep; sys_.power(a); }; };
    ask({L("Ausschalten", "Power"), suspended_ ? L("Ein Spiel ist noch geöffnet. Speichere es, bevor du neu startest oder ausschaltest.", "A game is still open. Save it before you restart or shut down.") : "",
         {{L("Standby", "Sleep"), p(Power::Sleep), icon::moon_, false},
          {L("Neu starten", "Restart"), p(Power::Reboot), icon::rotate_ccw_, false},
          {L("Ausschalten", "Shut down"), p(Power::Shutdown), icon::power_, false},
          {L("Original-HOME-Menü", "Original HOME menu"), [this, p] {
               ask({L("Original-HOME-Menü starten?", "Start the original HOME menu?"), L("VERTEX wird abgeschaltet und die Konsole startet neu. Zum Wiedereinschalten öffnest du VERTEX Recovery im Homebrew-Menü und drückst A.", "VERTEX is switched off and the console restarts. To enable it again, open VERTEX Recovery in the homebrew menu and press A."),
                    {{L("Neu starten", "Restart"), p(Power::StockHomeMenu), icon::undo_2_, true}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::house_});
           }, icon::undo_2_, false},
          {L("Abbrechen", "Cancel"), nullptr, icon::x_, false}}, icon::power_});
}

void App::game_menu(const Game &g) {
    auto id = g.id;
    Dialog d{g.title, "", {}, icon::ellipsis_};
    std::string t = std::string(info(g.platform).name);
    if (g.year) t += "  •  " + std::to_string(g.year);
    if (!g.developer.empty()) t += "  •  " + g.developer;
    if (!g.publisher.empty()) t += "  •  " + g.publisher;
    if (g.size) t += "\n" + format_size(g.size);
    if (!g.file.empty()) t += "\n/vertex/games/" + g.file;
    if (!g.version.empty()) t += std::string("\nVersion ") + g.version;
    if (g.dlc_count) t += "\n" + std::to_string(g.dlc_count) + " DLC";
    d.text = t;
    if (running(g)) d.options.push_back({L("Software schließen", "Close software"), [this] { if (close_running()) { requery(); toast(L("Software geschlossen", "Software closed"), icon::check_); } }, icon::x_, true});
    if (!g.native()) {
        d.options.push_back({L("Umbenennen", "Rename"), [this, id] { auto c = lib_.find(id); if (c) keyboard(L("Spiel umbenennen", "Rename game"), c->title, [this, id](const std::string &s) { auto c2 = lib_.find(id); if (c2 && !s.empty()) { c2->title = s; c2->edited = true; lib_.upsert(*c2); } }); }, icon::pencil_, false});
        d.options.push_back({L("Cover neu suchen", "Search cover again"), [this, id] {
            if (!settings_.online_metadata) { message(L("Online-Cover sind aus", "Online covers are off"), L("Schalte sie unter Einstellungen, Spiele & Emulatoren ein.", "Enable them under Settings, Games & emulators.")); return; }
            auto c = lib_.find(id); if (!c) return;
            if (c->region_name.empty()) { message(L("Kein Treffer in der Datenbank", "Not in the database"), L("Zu dieser Datei ist kein Name bekannt. Ein eigenes Cover kannst du über die Webseite des VERTEX Store hochladen.", "No name is known for this file. You can upload your own cover on the VERTEX Store web page.")); return; }
            { std::lock_guard l(cover_m_); cover_tried_.erase(id); c->cover.clear(); lib_.upsert(*c); cover_todo_.push_back(*c); } cover_cv_.notify_one(); }, icon::image_, false});
        d.options.push_back({L("Spiel löschen", "Delete game"), [this, id] {
            auto c = lib_.find(id); if (!c) return;
            ask({L("Spiel löschen?", "Delete game?"), c->title + L(" wird von der SD-Karte entfernt. Spielstände bleiben erhalten.", " will be removed from the SD card. Save data is kept."),
                 {{L("Löschen", "Delete"), [this, id] { lib_.remove(id); if (screen_ == Screen::Details) go(back_); else requery(); toast(L("Spiel gelöscht", "Game deleted"), icon::trash_2_); }, icon::trash_2_, true}, {L("Behalten", "Keep"), nullptr, 0, false}}, icon::trash_2_}); }, icon::trash_2_, true});
    }
    d.options.push_back({L("Schließen", "Close"), nullptr, 0, false});
    ask(std::move(d));
}

// ---- store -------------------------------------------------------------

void App::server(bool on) {
    if (!on) { if (web_) { web_->stop(); web_.reset(); } return; }
    if (web_ && web_->running()) return;
    if (st_.ip.empty()) { message(L("Keine Verbindung", "No connection"), L("Verbinde die Konsole zuerst mit dem WLAN oder LAN.", "Connect the console to Wi-Fi or LAN first.")); return; }
    WebServerConfig c;
    c.ip = st_.ip; c.index_html = index_html_;
    c.free_space = [this] { return sys_.storage().sd_free; };
    c.create_big_file = [this](const std::string &p, uint64_t n) { return sys_.create_big_file(p, n); };
    c.on_package = [this](const std::string &p) { return receive_package(p); };
    web_ = std::make_unique<WebServer>(lib_, importer_, c);
    if (!web_->start()) { web_.reset(); message(L("Server startet nicht", "Server did not start"), L("Port 8080 ist belegt oder das Netzwerk ist nicht bereit.", "Port 8080 is in use or the network is not ready.")); }
}

std::string App::import_text(const ImportResult &r) const {
    auto g = lib_.find(r.game_id);
    std::string name = g ? g->title : r.ident.internal_title;
    switch (r.status) {
    case ImportStatus::Added: return name + L(" wurde hinzugefügt", " was added");
    case ImportStatus::Duplicate: return name + L(" ist schon vorhanden", " already exists");
    case ImportStatus::NeedsPlatform: return L("Im Browser muss noch das System gewählt werden", "Choose the system in the browser");
    case ImportStatus::BiosAdded: return L("BIOS-Datei gespeichert", "BIOS file stored");
    case ImportStatus::Staged: return L("Teil einer Disc empfangen", "Part of a disc received");
    default: return std::string(L("Import abgelehnt: ", "Import rejected: ")) + r.error;
    }
}

void App::handle_imports() {
    if (!web_) return;
    for (auto &r : web_->take_results()) {
        if (r.status != ImportStatus::Staged) toast(import_text(r), r.status == ImportStatus::Added || r.status == ImportStatus::BiosAdded ? icon::check_ : icon::circle_alert_);
        import_log_.insert(import_log_.begin(), r);
        if (import_log_.size() > 50) import_log_.pop_back();
    }
    bool busy = web_->busy();
    if (busy != awake_) { awake_ = busy; sys_.keep_awake(busy); }
}

// ---- updates ------------------------------------------------------------
// Found on GitHub or sent from the PC; installed only when the user says so.

void App::run_checker(std::function<void()> work) {
#ifdef VERTEX_SINGLE_THREAD
    work();
#else
    if (checker_.joinable()) checker_.join();
    checker_ = std::thread([this, work = std::move(work)] {
        try { work(); }
        catch (const std::exception &) { { std::lock_guard l(box_m_); upd_error_ = "out_of_memory"; } upd_ = Upd::Failed; sys_.keep_awake(false); }
    });
#endif
}

void App::check_update(bool quiet) {
    auto s = upd_.load();
    if (s == Upd::Checking || s >= Upd::Received) { if (s != Upd::Failed) return; }
    if (!st_.online) { if (!quiet) message(L("Keine Internetverbindung", "No internet connection"), L("Verbinde die Konsole zuerst mit dem Internet.", "Connect the console to the internet first.")); return; }
    upd_ = Upd::Checking;
    run_checker([this, quiet] {
        if (quiet) clean_update();
        std::string body;
        // Not /latest: GitHub leaves out pre-releases there.
        if (!sys_.http_get("https://api.github.com/repos/DMC-Systems/VERTEX/releases?per_page=10", body, 4u << 20)) { upd_ = quiet ? Upd::None : Upd::Unreachable; return; }
        write_file_atomic(paths_.state() + "/update_check", std::to_string(time(nullptr)));
        if (auto r = newest_release(body, VERTEX_VERSION)) {
            { std::lock_guard l(box_m_); release_ = *r; }
            upd_ = Upd::Available;
            upd_news_ = quiet;
        } else upd_ = Upd::Current;
    });
}

// Runs once the new version has proved that it starts.
void App::clean_update() {
    auto dir = paths_.update();
    for (auto n : {"/applied", "/old", "/files", "/list.txt", "/download.zip"}) if (exists(dir + n)) remove_tree(dir + n);
}

// From the web server thread.
std::string App::receive_package(const std::string &path) {
    auto i = read_package(path);
    if (!i) return "not_a_package";
    if (compare_versions(i->version, VERTEX_VERSION) < 0) return "older_version";
    auto s = upd_.load();
    if (s == Upd::Checking || s == Upd::Downloading || s == Upd::Preparing || s == Upd::Ready) return "update_running";
    make_dirs(paths_.update());
    auto to = package_path(paths_);
    if (exists(to)) remove_tree(to);
    if (rename(path.c_str(), to.c_str())) return "write_failed";
    { std::lock_guard l(box_m_); release_ = {*i, "", ""}; }
    upd_ = Upd::Received;
    upd_news_ = true;
    return "";
}

void App::install_update() {
    auto s = upd_.load();
    if (s != Upd::Available && s != Upd::Received && s != Upd::Failed) return;
    Release r;
    { std::lock_guard l(box_m_); r = release_; upd_error_.clear(); }
    if (sys_.storage().sd_free < r.info.size * 5 / 2 + (256ull << 20)) { message(L("Zu wenig Speicherplatz", "Not enough space"), L("Für das Update müssen vorübergehend ", "The update temporarily needs ") + format_size(r.info.size * 5 / 2 + (256ull << 20)) + L(" auf der SD-Karte frei sein.", " of free space on the SD card.")); return; }
    upd_progress_ = 0;
    upd_cancel_ = false;
    upd_ = r.url.empty() ? Upd::Preparing : Upd::Downloading;
    sys_.keep_awake(true);
    run_checker([this, r] {
        auto fail = [this](const std::string &e) { { std::lock_guard l(box_m_); upd_error_ = e; } upd_ = Upd::Failed; sys_.keep_awake(false); };
        auto zip = package_path(paths_);
        if (!r.url.empty()) {
            make_dirs(paths_.update());
            zip = paths_.update() + "/download.zip";
            bool ok = sys_.http_download(r.url, zip, [&](uint64_t n) { if (r.info.size) upd_progress_ = float(double(n) / double(r.info.size)); return !quit_ && !upd_cancel_; });
            if (!ok) { if (exists(zip)) remove_tree(zip); fail(upd_cancel_ ? "cancelled" : "download_failed"); return; }
            upd_ = Upd::Preparing;
            upd_progress_ = 0;
            if (!r.sha256.empty() && file_sha256(zip, [this](uint64_t a, uint64_t b) { upd_progress_ = .3f * float(double(a) / double(std::max<uint64_t>(b, 1))); return !quit_; }) != r.sha256) { remove_tree(zip); fail("damaged_package"); return; }
        }
        float from = upd_progress_;
        auto e = stage_update(paths_, zip, VERTEX_VERSION, [&](uint64_t a, uint64_t b) { upd_progress_ = from + (1 - from) * float(double(a) / double(std::max<uint64_t>(b, 1))); return !quit_; });
        if (!e.empty()) { fail(e); return; }
        remove_tree(zip);
        upd_ = Upd::Ready;
    });
}

std::string App::update_error(const std::string &c) const {
    if (c == "cancelled") return L("Abgebrochen. Es wurde nichts verändert.", "Cancelled. Nothing was changed.");
    if (c == "download_failed") return L("Der Download ist abgebrochen. Prüfe die Internetverbindung.", "The download stopped. Check the internet connection.");
    if (c == "damaged_package" || c == "not_a_package") return L("Das Paket ist beschädigt. Es wurde nichts verändert.", "The package is damaged. Nothing was changed.");
    if (c == "foreign_file") return L("Das Paket enthält Dateien, die nicht zu VERTEX gehören, und wurde abgelehnt.", "The package holds files that do not belong to VERTEX and was refused.");
    if (c == "wrong_base") return L("Dieses kleine Update passt nicht zu deiner Version. Nimm das vollständige Paket.", "This small update does not fit your version. Use the full package.");
    if (c == "out_of_memory") return L("Der Arbeitsspeicher hat nicht gereicht. Starte VERTEX neu und versuche es noch einmal.", "There was not enough memory. Restart VERTEX and try again.");
    if (c == "older_version") return L("Das Paket ist älter als die installierte Version.", "The package is older than the installed version.");
    if (c == "already_installed") return L("Diese Version ist schon vollständig installiert.", "This version is already completely installed.");
    return L("Die Dateien konnten nicht auf die SD-Karte geschrieben werden.", "The files could not be written to the SD card.");
}

void App::screenshot() {
    std::vector<uint8_t> px; int w, h;
    if (!g_.read_pixels(px, w, h)) { toast(L("Screenshot fehlgeschlagen", "Screenshot failed"), icon::circle_alert_); return; }
    auto dir = paths_.root + "/screenshots";
    make_dirs(dir);
    char name[64];
    snprintf(name, sizeof name, "/VERTEX_%04d%02d%02d_%lld.jpg", st_.year, st_.month, st_.day, static_cast<long long>(time(nullptr)));
    bool ok = stbi_write_jpg((dir + name).c_str(), w, h, 3, px.data(), 92) != 0;
    toast(ok ? L("Screenshot im Album gespeichert", "Screenshot saved to the album") : L("Screenshot fehlgeschlagen", "Screenshot failed"), icon::camera_);
}

// ---- frame -------------------------------------------------------------

void App::handle_events() {
    for (auto e : sys_.poll()) switch (e) {
        case Event::Home:
            if (screen_ == Screen::Boot || leave_.active) break;
            if (kb_.open) { kb_.open = false; break; }
            if (!dialogs_.empty()) { dialogs_.clear(); break; }
            if (sheet_) { sheet_ = false; break; }
            if (cc_) { cc_ = false; break; }
            if (capture_ >= 0) { capture_ = -1; break; }
            if (screen_ == Screen::Home || screen_ == Screen::Login || screen_ == Screen::Profiles) open_cc_ = true;
            else go(Screen::Home);
            break;
        case Event::GamesChanged: native_dirty_ = true; break;
        case Event::LaunchFailed: start_failed_ = true; break;   // may arrive while still loading
        case Event::GameCardError: message(L("Spielkarte nicht lesbar", "Game card not readable"), L("Nimm die Karte heraus und stecke sie wieder ein.", "Remove the card and insert it again.")); break;
        case Event::SdRemoved: message(L("SD-Karte entfernt", "SD card removed"), L("VERTEX läuft von der SD-Karte. Stecke sie wieder ein und starte die Konsole neu.", "VERTEX runs from the SD card. Insert it again and restart the console.")); break;
        case Event::Resumed: next_status_ = 0; break;
    }
    if (start_failed_ && loaded_ && screen_ != Screen::Boot) { start_failed_ = false; launch_failed(); }
    if (native_dirty_ && loaded_ && screen_ != Screen::Boot) {
        native_dirty_ = false;
        native_all_ = sys_.native_games([](int, int) {});
        set_native();
        refresh_stats(); requery();
    }
}

bool App::frame(const Input &raw, double now, int x, int y, int w, int h, uint32_t fbo) {
    dt_ = last_ < 0 ? 0 : float(std::clamp(now - last_, 0.0, .05));
    last_ = now_ = now;
    handle_events();
    audio_.silence(leave_.active || quiet_);
    audio_.music(settings_.music, settings_.music_volume);
    if (save_at_ > 0 && (now >= save_at_ || leave_.active)) save_settings();
    if (now >= next_status_) {
        next_status_ = now + 1;
        st_ = sys_.status();
        if (cc_ || screen_ == Screen::Settings) pads_ = sys_.controllers();
    }
    if (loaded_ && screen_ != Screen::Boot) {
        handle_imports();
        std::vector<std::string> fresh;
        { std::lock_guard l(box_m_); fresh.swap(fresh_covers_); }
        for (auto &k : fresh) tex_.forget(k);
        if (upd_news_.exchange(false)) { std::lock_guard l(box_m_); toast("VERTEX " + release_.info.version + L(" ist verfügbar", " is available"), icon::download_); }
        if (healthy_ && !upd_checked_) {
            upd_checked_ = true;
            if (auto u = paths_.update() + "/undone"; exists(u)) { remove_tree(u); message(L("Update zurückgenommen", "Update taken back"), L("Die neue Version ist dreimal nicht gestartet. VERTEX hat die vorherige Version wiederhergestellt.", "The new version did not start three times. VERTEX has restored the previous version.")); }
            std::string t; read_file(paths_.state() + "/update_check", t);
            bool due = settings_.auto_update_check && std::abs(double(time(nullptr)) - atof(t.c_str())) > 86400;
            if (upd_ == Upd::None) { if (due && st_.online) check_update(true); else run_checker([this] { clean_update(); }); }
        }
        if (upd_ == Upd::Ready) {
            if (reboot_at_ == 0) { reboot_at_ = now + 3; if (profile_) profile_->save(); save_settings(); }
            else if (now > reboot_at_) { reboot_at_ = 1e18; if (web_) { web_->stop(); web_.reset(); } quiet_ = true; sys_.power(Power::Reboot); }
        }
        if (lib_.revision() != seen_rev_) requery();
    }
    tex_.pump(dt_, screen_ == Screen::Boot ? 6 : 2);

    Input in = raw;
    if (leave_.active || screen_ == Screen::Boot) in = {};
    ui_.begin(in, dt_);
    int top = !dialogs_.empty() ? 30 + int(dialogs_.size()) : kb_.open ? 25 : sheet_ ? 20 : cc_ ? 10 : capture_ >= 0 ? 5 : 0;
    ui_.set_top(top);
    enter_ = std::min(1.f, enter_ + dt_ * 4.5f);

    g_.begin(x, y, w, h, fbo);
    float strength = 0;
    switch (screen_) { case Screen::Login: case Screen::Boot: strength = 1; break; case Screen::Profiles: strength = .8f; break; case Screen::Home: strength = .30f; break; default: strength = .22f; }
    strength = ui_.anim(hash_id("bg"), strength, 5);
    if (cc_ && !open_cc_) g_.draw_blur(1);
    else {
        g_.background(now, strength, accent());
        ui_.set_layer(0);
        float e = 1 - std::pow(1 - enter_, 3.f);
        g_.set_opacity(e); g_.set_offset(0, (1 - e) * 22);
        draw_screen(screen_, now, w, h);
        g_.set_opacity(1); g_.set_offset(0, 0);
    }
    if (shot_) { shot_ = false; screenshot(); if (screen_ == Screen::Album) load_album(); }
    if (open_cc_) { open_cc_ = false; cc_ = true; g_.capture_blur(); ui_.snap(hash_id("cc"), 0); ui_.clear_focus(10); pads_ = sys_.controllers(); snd(1); }
    if (capture_ >= 0 && !(cc_)) draw_capture();
    if (cc_) draw_control_center();
    if (sheet_) draw_sheet();
    if (kb_.open) draw_keyboard();
    draw_dialogs();
    draw_toasts();

    ui_.end();
    if (ui_.moved()) snd(0);
    bool keep = true;
    if (leave_.active) {
        leave_.t += dt_ / .32f;
        float t = std::min(1.f, leave_.t);
        g_.fill({0, 0, kW, kH}, 0, {0, 0, 0, t});
        if (!leave_.art.empty()) { auto &a = tex_.get(leave_.art); float s = 420 + 60 * t; g_.shadow({960 - s / 2, 540 - s / 2, s, s}, 30, 60, .6f * t); g_.image(a.tex, {960 - s / 2, 540 - s / 2, s, s}, 30, t); }
        if (leave_.t >= 1.25f) {
            leave_.active = false;
            if (!healthy_) { healthy_ = true; sys_.report_healthy(); }
            if (web_) { web_->stop(); web_.reset(); }
            if (profile_) profile_->save();
            std::string err;
            if (leave_.fn(err)) keep = false;
            else message(L("Start fehlgeschlagen", "Launch failed"), err);
        }
    }
    g_.end();
    if (!healthy_ && loaded_ && screen_ != Screen::Boot && ++good_frames_ >= 60) { healthy_ = true; sys_.report_healthy(); }
    return keep;
}

void App::draw_screen(Screen s, double now, int w, int h) {
    switch (s) {
    case Screen::Boot: draw_boot(now, w, h); break;
    case Screen::Login: draw_login(); break;
    case Screen::Profiles: draw_profiles(); break;
    case Screen::Home: draw_home(); break;
    case Screen::Library: draw_library(); break;
    case Screen::Details: draw_details(); break;
    case Screen::Album: draw_album(); break;
    case Screen::Store: draw_store(); break;
    case Screen::Apps: draw_apps(); break;
    case Screen::Settings: draw_settings(); break;
    }
}

// ---- text helpers ------------------------------------------------------

std::string App::play_time(uint64_t s) const {
    if (s >= 3600 * 10) return std::to_string(s / 3600) + " h";
    if (s >= 3600) return std::to_string(s / 3600) + " h " + std::to_string(s % 3600 / 60) + " min";
    if (s >= 60) return std::to_string(s / 60) + " min";
    return s ? L("Unter 1 min", "Under 1 min") : "–";
}

std::string App::when(int64_t t) const {
    if (t <= 0) return L("Noch nie", "Never");
    time_t n = time(nullptr), tt = time_t(t);
    tm a = *localtime(&n), b = *localtime(&tt);
    a.tm_hour = b.tm_hour = 12; a.tm_min = b.tm_min = a.tm_sec = b.tm_sec = 0;
    int d = int((mktime(&a) - mktime(&b) + 43200) / 86400);
    if (d <= 0) return L("Heute", "Today");
    if (d == 1) return L("Gestern", "Yesterday");
    if (d < 7) return de_ ? "Vor " + std::to_string(d) + " Tagen" : std::to_string(d) + " days ago";
    char s[32];
    snprintf(s, sizeof s, de_ ? "%02d.%02d.%04d" : "%02d/%02d/%04d", b.tm_mday, b.tm_mon + 1, b.tm_year + 1900);
    return s;
}

std::string App::clock() const { char s[16]; snprintf(s, sizeof s, "%02d:%02d", st_.hour, st_.minute); return s; }

}
