// SPDX-License-Identifier: GPL-2.0-only
// Drives the real shell with simulated buttons on an offscreen context.
//   shell_tests <asset dir>
#include "../shell/platform/host/gl_context.hpp"
#include "../shell/platform/host/mock_system.hpp"
#include "app.hpp"
#include <vertex/util.hpp>
#include <chrono>
#include <cstdlib>
#include <thread>

using namespace vertex;

static int failed = 0, total = 0;
#define CHECK(c) do { total++; if (!(c)) { failed++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Rig {
    GlContext &gl; Gfx &g; MockSystem sys; Paths paths; App app; double t = 0; bool alive = true;
    Rig(GlContext &c, Gfx &gfx, const std::string &assets, const std::string &root, const std::function<void(MockSystem &)> &setup) : gl(c), g(gfx), paths{root + "/vertex"}, app(sys, gfx, paths, assets) { setup(sys); app.start(); }
    void step(int n = 1, Input in = {}) { for (int i = 0; i < n && alive; i++) { alive = app.frame(in, t, 0, 0, 640, 360, gl.fbo); in.down = 0; t += 1 / 60.0; } }
    void press(uint32_t b) { step(1, {b, b}); step(4); }
    void boot(Screen until) { for (int i = 0; i < 3000 && app.screen() != until; i++) { step(6); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } step(10); }
};

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    char tmpl[] = "/tmp/vertex-shell-XXXXXX";
    std::string root = mkdtemp(tmpl), assets = argv[1];
    GlContext gl; Gfx g;
    if (!gl.init(640, 360) || !g.init(assets)) { printf("no GLES3: %s\n", g.error().c_str()); return 1; }
    auto games = [](MockSystem &s) { Game n; n.platform = Platform::Switch; n.id = "sw-0100000000010000"; n.title_id = 0x0100000000010000; n.title = "Native One"; s.native.push_back(n); n.id = "sw-0100000000020000"; n.title_id = 0x0100000000020000; n.title = "Native Two"; s.native.push_back(n); };

    {   // Cold start: animation, login, profiles, home, launch
        Rig r(gl, g, assets, root, games);
        CHECK(r.app.screen() == Screen::Boot);
        r.step(30);
        CHECK(r.sys.healthy == 0);
        r.boot(Screen::Login);
        CHECK(r.app.screen() == Screen::Login);
        r.press(kA);
        CHECK(r.app.screen() == Screen::Profiles);
        r.press(kRight); r.press(kLeft); r.press(kA);
        CHECK(r.app.screen() == Screen::Home);
        r.step(80);
        CHECK(r.sys.healthy == 1);                       // reported exactly once
        r.press(kR); CHECK(r.app.screen() == Screen::Library);
        r.press(kL); CHECK(r.app.screen() == Screen::Home);
        r.sys.events.push_back(Event::Home); r.step(20); // HOME opens the quick menu, HOME closes it
        r.sys.events.push_back(Event::Home); r.step(5);
        r.press(kA); r.step(60);
        CHECK(!r.alive);
        CHECK(r.sys.last_launch == std::to_string(0x0100000000010000ull));
        CHECK(r.sys.last_argv == r.sys.list[0].id);
        CHECK(r.sys.healthy == 1);
    }
    {   // Sound: boot sound, hand-over to the music, silence in games
        Rig r(gl, g, assets, root, games);
        int64_t clock = 0, start = -1, impact = -1; int loud = 0; bool quiet_end = true;
        auto run = [&](int n, Input in = {}) {
            for (int i = 0; i < n && r.alive; i++) {
                r.step(1, in); in.down = 0;
                int16_t b[1600] = {}; if (r.sys.pull) r.sys.pull(b, 800);
                int peak = 0; for (auto s : b) peak = std::max(peak, std::abs(int(s)));
                if (impact < 0 && peak > 12000) impact = clock;
                clock += 800;
                if (auto p = r.app.test_audio().music_position(); start < 0 && p >= 0) { start = clock - p; loud = peak; }
                quiet_end = peak == 0;
            }
        };
        run(60); for (int i = 0; i < 2000 && !r.app.loaded(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        run(540);
        CHECK(r.app.screen() == Screen::Login);
        CHECK(impact > 110000 && impact < 130000);       // with the picture, 2.6 s
        CHECK(start - impact >= Audio::kPickup - 800 && start - impact <= Audio::kPickup + 800);   // in time, no gap
        CHECK(loud > 1000);
        r.press(kA); r.press(kA); CHECK(r.app.screen() == Screen::Home);
        run(60, {kA, kA});                               // starts the game
        CHECK(!r.alive); CHECK(quiet_end);
    }
    {   // The switch in the settings, and the loop over its end
        Rig r(gl, g, assets, root, [&](MockSystem &s) { games(s); s.cold = false; s.user = s.list[0].id; });
        r.boot(Screen::Home);
        std::vector<int16_t> b(48000 * 2);
        auto peak = [&] { r.sys.pull(b.data(), 48000); r.sys.pull(b.data(), 48000); int p = 0; for (auto s : b) p = std::max(p, std::abs(int(s))); return p; };
        CHECK(peak() > 500);
        // No click where the loop closes: its largest step is an ordinary one.
        int seam = 0, usual = 0; int16_t last = 0;
        for (int i = 0; i < 180 * 100; i++) {
            auto p = r.app.test_audio().music_position();
            r.sys.pull(b.data(), 480);
            int &s = p >= Audio::kLoop - 960 || p < Audio::kFade + 960 ? seam : usual;
            for (size_t k = 0; k < 960; k += 2) { if (i || k) s = std::max(s, std::abs(b[k] - last)); last = b[k]; }
        }
        printf("largest step %d, around the join %d\n", usual, seam);
        CHECK(seam > 0 && seam <= usual);
        CHECK(r.app.test_audio().music_position() < Audio::kLoop + Audio::kFade);
        r.app.test_settings(SettingsPage::Audio); r.step(10);
        r.step(2, {0, 0, true, 1000, 315}); r.step(3); CHECK(peak() == 0);
        Settings st; st.load(r.paths); CHECK(!st.music && st.sounds && st.boot_sound);
        r.press(kA); r.step(3); CHECK(peak() > 500);
    }
    {   // A failed launch keeps the shell running
        Rig r(gl, g, assets, root, [&](MockSystem &s) { games(s); s.cold = false; s.user = s.list[1].id; s.launch_ok = false; });
        r.boot(Screen::Home);
        CHECK(r.app.screen() == Screen::Home);           // warm start goes straight home
        r.press(kA); r.step(60);
        CHECK(r.alive && !r.sys.last_launch.empty());
        r.press(kA);                                     // close the message
        r.sys.last_launch.clear(); r.press(kDown); r.press(kA); r.step(60);
        CHECK(!r.sys.last_launch.empty());               // recent tile below the hero
    }
    {   // Retro game: session, argv, play time after coming back
        Paths p{root + "/vertex"};
        write_file_atomic(p.games() + "/nes/Demo.nes", std::string("NES\x1a", 4));
        make_dirs(p.games() + "/nes"); make_dirs(p.cores());
        write_file_atomic(p.games() + "/nes/Demo.nes", "x");
        write_file_atomic(p.cores() + "/fceumm_libretro_libnx.nro", "x");
        write_file_atomic(p.library_file(), R"({"version":1,"games":[{"id":"nes-1","title":"Demo","platform":"nes","file":"nes/Demo.nes"}]})");
        {
            Rig r(gl, g, assets, root, [&](MockSystem &s) { s.cold = false; s.user = s.list[0].id; });
            r.boot(Screen::Home);
            r.press(kA); r.step(60);
            CHECK(!r.alive);
            CHECK(r.sys.last_launch == p.cores() + "/fceumm_libretro_libnx.nro");
            CHECK(r.sys.last_argv.find("nes/Demo.nes\"") != std::string::npos);
            CHECK(exists(p.state() + "/retroarch.cfg"));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2100));
        Rig r(gl, g, assets, root, [&](MockSystem &s) { s.cold = false; s.user = s.list[0].id; });
        r.boot(Screen::Home);
        Profile prof(p, r.sys.list[0].id); prof.load();
        CHECK(prof.stats("nes-1").seconds >= 2 && prof.stats("nes-1").seconds < 20);
        CHECK(prof.stats("nes-1").launches == 1);
    }
    {   // Paused game: resume, then ask before another one replaces it
        Rig r(gl, g, assets, root, [&](MockSystem &s) { games(s); s.cold = false; s.user = s.list[0].id; s.paused = 0x0100000000020000; });
        r.boot(Screen::Home);
        r.press(kA); r.step(60);
        CHECK(r.sys.last_launch == "resume");
    }
    {   // Big emulators borrow the process of an installed title
        Paths p{root + "/vertex"};
        make_dirs(p.games() + "/n64"); write_file_atomic(p.games() + "/n64/Big.z64", "x"); make_dirs(p.games() + "/3ds"); write_file_atomic(p.games() + "/3ds/Cube.3ds", "x");
        write_file_atomic(p.cores() + "/mupen64plus_next_libretro_libnx.nro", "x"); make_dirs(p.emulators()); write_file_atomic(p.emulators() + "/dekopon.nro", "x");
        auto before = std::string(); read_file(p.library_file(), before);
        write_file_atomic(p.library_file(), R"({"version":1,"games":[{"id":"n64-1","title":"Big","platform":"n64","file":"n64/Big.z64"},{"id":"3ds-1","title":"Cube","platform":"3ds","file":"3ds/Cube.3ds"}]})");
        auto some = [&](MockSystem &s) { games(s); s.native[0].title_id = 0x0100152000022000; s.cold = false; s.user = s.list[0].id; };
        {
            Rig r(gl, g, assets, root, some); r.boot(Screen::Home);
            r.app.test_details("n64-1"); r.step(10); r.press(kA); r.step(60);
            CHECK(!r.alive && r.sys.last_launch == "app:" + p.cores() + "/mupen64plus_next_libretro_libnx.nro");
            CHECK(r.sys.last_hosts.size() > 1 && r.sys.last_hosts.back() == 0x0100152000022000 && r.sys.last_host_user == r.sys.list[0].id);
        }
        {   // paused with HOME: the same game resumes, another one asks first
            Rig r(gl, g, assets, root, [&](MockSystem &s) { some(s); s.paused = System::kEmulator; s.paused_args = "\"x.nro\" -c \"y\" \"" + p.games() + "/n64/Big.z64\""; });
            r.boot(Screen::Home);
            r.app.test_details("3ds-1"); r.step(10); r.press(kA); r.step(60); CHECK(r.alive && r.sys.last_launch.empty()); r.press(kB); r.step(10);
            r.app.test_details("n64-1"); r.step(10); r.press(kA); r.step(60); CHECK(!r.alive && r.sys.last_launch == "resume"); CHECK(exists(p.state() + "/session.json"));
        }
        for (bool none : {true, false}) {   // no title installed, or none that Horizon lets start: an applet with full memory
            for (std::string id : {"n64-1", "3ds-1"}) {
                remove_tree(p.state() + "/session.json");
                Rig r(gl, g, assets, root, [&](MockSystem &s) { if (none) { s.cold = false; s.user = s.list[0].id; } else { some(s); s.titles_ok = false; } s.last_title = 7; }); r.boot(Screen::Home);
                r.app.test_details(id); r.step(10); r.press(kA); r.step(60);
                CHECK(!r.alive && r.sys.last_launch.starts_with("app:") && r.sys.last_title == 0);
            }
        }
        {   // a start that ended at once is reported without a word from Horizon
            write_file_atomic(p.state() + "/session.json", R"({"game":"n64-1","profile":"00000000000000000000000000000001","started":)" + std::to_string(time(nullptr)) + R"(,"full":true})");
            Rig r(gl, g, assets, root, some); r.boot(Screen::Home); r.step(10); r.press(kA); r.step(60);
            CHECK(r.sys.last_launch == p.cores() + "/mupen64plus_next_libretro_libnx.nro");
        }
        {   // a failed start in place of a title: cores can go on without one
            for (std::string id : {"n64-1", "3ds-1"}) {
                write_file_atomic(p.state() + "/session.json", R"({"game":")" + id + R"(","profile":"00000000000000000000000000000001","started":1,"full":true})");
                Rig r(gl, g, assets, root, [&](MockSystem &s) { some(s); s.events.push_back(Event::LaunchFailed); }); r.boot(Screen::Home);
                r.step(10); r.press(kA); r.step(60);
                CHECK(r.sys.last_launch == (id == "n64-1" ? p.cores() + "/mupen64plus_next_libretro_libnx.nro" : ""));
            }
        }
        {   // a guest comes back as a guest, and only lends a console profile for the start
            write_file_atomic(p.state() + "/session.json", R"({"game":"n64-1","profile":"guest","started":1})");
            Rig r(gl, g, assets, root, some); r.boot(Screen::Home);
            r.app.test_details("n64-1"); r.step(10); r.press(kA); r.step(60); CHECK(!r.alive && r.sys.last_argv.find("retroarch.cfg") != std::string::npos); std::string cfg; read_file(p.state() + "/retroarch.cfg", cfg); CHECK(cfg.find("/saves/guest/") != std::string::npos);
        }
        write_file_atomic(p.library_file(), before); remove_tree(p.state() + "/session.json");
    }
    {   // Update from GitHub: found, described, installed on request, restart
        Paths p{root + "/vertex"};
        auto rig = [&](MockSystem &s) { games(s); s.cold = false; s.user = s.list[0].id; s.http_ok = true;
            s.http_body = R"([{"tag_name":"v9.0.0","body":"<!-- de\n- Neu\n-->","assets":[{"name":"VERTEX-9.0.0.zip","size":100,"browser_download_url":"https://github.com/o/r.zip"}]}])"; };
        Rig r(gl, g, assets, root, rig); r.boot(Screen::Home);
        for (int i = 0; i < 400 && r.app.test_update() != 4; i++) { r.step(1); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        CHECK(r.app.test_update() == 4); CHECK(r.sys.last_url.ends_with("VERTEX/releases?per_page=10")); CHECK(r.sys.powers.empty());
        r.app.test_store(StorePage::Updates, false); r.step(20);
        r.sys.download = assets + "/games.vxdb"; r.app.test_install();                  // not a package: refused, nothing staged
        for (int i = 0; i < 2000 && r.app.test_update() != 9; i++) { r.step(1); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        CHECK(r.app.test_update() == 9 && !exists(p.update() + "/ready") && r.sys.powers.empty());
    }
    {   // Guest mode never starts a native game with somebody's saves
        Rig r(gl, g, assets, root, [&](MockSystem &s) { games(s); });
        r.boot(Screen::Login);
        r.press(kDown); r.press(kA);
        CHECK(r.app.screen() == Screen::Home);
        r.app.test_details("sw-0100000000010000"); r.step(10); r.press(kA); r.step(60);
        CHECK(r.alive && r.sys.last_launch.empty());
    }
    {   // Games on the console storage are hidden, a running one stays reachable
        auto some = [&](MockSystem &s) { games(s); s.native[1].internal = true; s.cold = false; s.user = s.list[0].id; };
        Paths p{root + "/vertex"};
        {
            Rig r(gl, g, assets, root, some); r.boot(Screen::Home);
            CHECK(r.app.library().find("sw-0100000000010000") && !r.app.library().find("sw-0100000000020000"));
            r.sys.events.push_back(Event::GamesChanged); r.step(5);
            CHECK(!r.app.library().find("sw-0100000000020000"));
            r.app.test_settings(SettingsPage::Games); r.step(10); r.step(2, {0, 0, true, 1000, 205}); r.step(3);   // first row: the switch
            CHECK(r.app.library().find("sw-0100000000020000"));
            r.press(kA);
            CHECK(!r.app.library().find("sw-0100000000020000"));
        }
        Settings st; st.load(p); CHECK(!st.show_internal_games);
        Rig r(gl, g, assets, root, [&](MockSystem &s) { some(s); s.paused = 0x0100000000020000; }); r.boot(Screen::Home);
        CHECK(r.app.library().find("sw-0100000000020000"));
    }
    {   // Entries without game data never show up, whatever the setting, and carry no emulator
        auto some = [&](MockSystem &s) { games(s); s.native[0].missing = true; s.cold = false; s.user = s.list[0].id; };
        Rig r(gl, g, assets, root, some); r.boot(Screen::Home);
        auto gone = r.sys.native[0].title_id;
        CHECK(!r.app.library().find(r.sys.native[0].id) && r.app.library().find(r.sys.native[1].id));
        auto h = r.app.test_hosts();
        CHECK(!h.empty() && std::find(h.begin(), h.end(), gone) == h.end());
        r.app.test_settings(SettingsPage::Games); r.step(10); r.step(2, {0, 0, true, 1000, 205}); r.step(3);
        CHECK(!r.app.library().find(r.sys.native[0].id));
        r.press(kA);
    }
    {   // Album: Horizon captures and own files, filter, viewer, delete, video
        Paths p{root + "/vertex"};
        make_dirs(p.root + "/screenshots");
        write_file_atomic(p.root + "/screenshots/Demo-270101-101112.png", "x");
        write_file_atomic(p.root + "/screenshots/notes.txt", "x");
        Rig r(gl, g, assets, root, [&](MockSystem &s) { games(s); s.sample_captures(s.native); s.cold = false; s.user = s.list[0].id; });
        r.boot(Screen::Home);
        r.press(kR); r.press(kR);
        CHECK(r.app.screen() == Screen::Album && r.app.test_album() == 8);
        r.press(kZR); CHECK(r.app.test_album() == 6);
        r.press(kZR); CHECK(r.app.test_album() == 2);
        r.press(kA); r.press(kRight); r.press(kB);       // open, page, close
        CHECK(r.app.screen() == Screen::Album);
        r.press(kA); r.press(kX); r.press(kDown); r.press(kA); r.step(10);   // delete, but keep
        CHECK(r.sys.shots.size() == 7);
        r.press(kX); r.press(kA); r.step(10);            // delete
        CHECK(r.sys.shots.size() == 6 && r.app.test_album() == 1);
        r.press(kA); r.step(60);                         // a video opens the system album
        CHECK(!r.alive && r.sys.last_launch == "external" + std::to_string(int(External::Album)));
        CHECK(exists(p.root + "/screenshots/Demo-270101-101112.png"));
    }
    {   // Every screen survives a long random walk
        Rig r(gl, g, assets, root, [&](MockSystem &s) { games(s); s.cold = false; s.user = s.list[0].id; s.launch_ok = false; });
        r.boot(Screen::Home);
        srand(7);
        std::set<int> seen;
        const uint32_t b[] = {kA, kA, kB, kX, kY, kL, kR, kZL, kZR, kPlus, kMinus, kUp, kDown, kDown, kLeft, kRight, kRight};
        for (int i = 0; i < 1500 && r.alive; i++) { uint32_t k = b[size_t(rand()) % std::size(b)]; r.step(1, {k, k}); seen.insert(int(r.app.screen())); if (i % 97 == 0) r.sys.events.push_back(Event::Home); }
        CHECK(r.alive || r.sys.last_launch.starts_with("external"));
        CHECK(seen.size() >= 4);
        printf("random walk: %zu screens, last action %s\n", seen.size(), r.sys.last_launch.c_str());
    }
    g.shutdown();
    printf("%d checks, %d failed\n", total, failed);
    return failed != 0;
}
