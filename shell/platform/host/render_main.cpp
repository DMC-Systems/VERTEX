// SPDX-License-Identifier: GPL-2.0-only
// Renders every screen to PNG:  shell_render <asset dir> <data root> <out dir> [w h] [en]
#include "../../src/app.hpp"
#include "gl_context.hpp"
#include "mock_system.hpp"
#include <vertex/util.hpp>
#include <stb_image_write.h>
#include <cstring>
#include <thread>
#include <chrono>

using namespace vertex;

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    std::string assets = argv[1], root = argv[2], out = argv[3];
    int w = argc > 5 ? atoi(argv[4]) : 1920, h = argc > 5 ? atoi(argv[5]) : 1080;
    GlContext gl;
    if (!gl.init(w, h)) { fprintf(stderr, "no GLES3 context\n"); return 1; }
    Gfx g;
    if (!g.init(assets)) { fprintf(stderr, "gfx: %s\n", g.error().c_str()); return 1; }
    MockSystem sys;
    sys.de = !(argc > 6 && !strcmp(argv[6], "en"));
    sys.art_dir = root + "/art"; sys.user = sys.list[0].id;
    auto add = [&](uint64_t id, const char *t, const char *pub, const char *ver, int dlc) { Game n; n.platform = Platform::Switch; n.title_id = id; char b[32]; snprintf(b, sizeof b, "sw-%016llx", static_cast<unsigned long long>(id)); n.id = b; n.title = t; n.publisher = pub; n.version = ver; n.dlc_count = dlc; n.size = 7ull << 30; sys.native.push_back(n); };
    add(0x0100000000010000, "Nova Kart Deluxe", "Beispiel Studio", "3.0.4", 2);
    add(0x0100000000020000, "Chronicles of the Wild Horizon", "Beispiel Studio", "1.6.0", 1);
    add(0x0100000000030000, "Metro Drift", "Beispiel Studio", "1.0.1", 0);
    sys.sample_captures(sys.native);
    Paths paths{root + "/vertex"};
    App app(sys, g, paths, assets);
    app.start();
    double t = 0;
    auto run = [&](double secs, Input in = {}) { bool ok = true; for (int i = 0, n = std::max(1, int(secs * 60)); i < n && ok; i++) { ok = app.frame(in, t, 0, 0, w, h, gl.fbo); in.down = 0; t += 1 / 60.0; } return ok; };
    auto shot = [&](const std::string &name) {
        for (int i = 0; i < 400 && !app.idle(); i++) { run(1 / 60.0); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        run(.8);
        std::vector<uint8_t> px; int pw, ph; g.read_pixels(px, pw, ph);
        stbi_write_png((out + "/" + name + ".png").c_str(), pw, ph, 3, px.data(), pw * 3);
        printf("%s: %d draw calls\n", name.c_str(), g.draw_calls());
    };
    auto raw = [&](const std::string &name) { std::vector<uint8_t> px; int pw, ph; g.read_pixels(px, pw, ph); stbi_write_png((out + "/" + name + ".png").c_str(), pw, ph, 3, px.data(), pw * 3); };
    run(3.2); raw("0-boot");
    for (int i = 0; i < 600 && app.screen() == Screen::Boot; i++) { run(1 / 60.0); std::this_thread::sleep_for(std::chrono::milliseconds(3)); }
    shot("1-login");
    app.go(Screen::Profiles); shot("2-profiles");
    app.test_user(sys.list[0].id);
    app.go(Screen::Home); shot("3-home");
    app.go(Screen::Library); shot("4-library");
    app.test_details("sw-0100000000020000"); shot("5-details");
    app.go(Screen::Album); shot("5b-album"); app.test_capture(0); shot("5c-album-picture"); app.test_capture(1); shot("5d-album-video");
    app.test_store(StorePage::Install, true); shot("6-store");
    app.go(Screen::Library); run(1); app.test_control_center(); shot("7-control-center");
    sys.events.push_back(Event::Home);
    app.test_settings(SettingsPage::General); shot("8-settings");
    app.test_settings(SettingsPage::Games); shot("8b-settings-games");
    app.test_settings(SettingsPage::Audio); shot("8c-settings-audio");
    app.go(Screen::Apps); shot("9-apps");
    app.test_store(StorePage::Manage, false); shot("9b-manage");
    app.test_store(StorePage::Updates, false); shot("9c-update-none");
    app.test_release(R"([{"tag_name":"v0.9.0","body":"### Highlights\n- Twelve new systems: N64, DS, 3DS, GameCube, Wii, Wii U, PSP, PS2, Saturn, Dreamcast, arcade and Neo Geo\n- Boot sound and background music in the menu, silent in games\n- Updates on the console itself: from your PC over the home network or from GitHub\n<!-- de\n- Zwölf neue Systeme: N64, DS, 3DS, GameCube, Wii, Wii U, PSP, PS2, Saturn, Dreamcast, Arcade und Neo Geo\n- Start-Sound und Hintergrundmusik im Menü, in Spielen ist sie still\n- Updates direkt auf der Konsole: vom PC übers Heimnetz oder von GitHub\n-->","assets":[{"name":"VERTEX-0.9.0.zip","size":912000000,"browser_download_url":"https://github.com/x"}]}])"); shot("9d-update");
    app.test_keyboard(); shot("9c-keyboard"); run(.1, {kB});
    app.test_power(); shot("9d-power");
    app.stop();
    g.shutdown();
}
