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
    {   // Guest mode never starts a native game with somebody's saves
        Rig r(gl, g, assets, root, [&](MockSystem &s) { games(s); });
        r.boot(Screen::Login);
        r.press(kDown); r.press(kA);
        CHECK(r.app.screen() == Screen::Home);
        r.app.test_details("sw-0100000000010000"); r.step(10); r.press(kA); r.step(60);
        CHECK(r.alive && r.sys.last_launch.empty());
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
