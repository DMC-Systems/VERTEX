// SPDX-License-Identifier: GPL-2.0-only
// The VERTEX shell in a browser. page.html owns the loop and the input and
// calls the functions below; docs/BROWSER.md lists what is simulated.
#include "../../src/app.hpp"
#include "imports.hpp"
#include "web_system.hpp"
#include <vertex/util.hpp>
#include <GLES3/gl3.h>
#include <emscripten/html5.h>
#include <json.hpp>
#include <memory>

using namespace vertex;

namespace {

const std::string kAssets = "/romfs", kSd = "/sd", kRoot = kSd + "/vertex";
WebSystem g_sys;
Gfx g_gfx;
std::unique_ptr<App> g_app;
std::string g_out;

const char *reply(const nlohmann::json &j) { g_out = j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace); return g_out.c_str(); }

// Sample library. The game files are empty: only names and artwork are shown.
void seed() {
    Paths p{kRoot}; p.create(); make_dirs(kSd + "/switch");
    struct S { const char *id, *title, *key, *file, *genre; int year, players; Platform pf; int hours, launches, days; bool fav; };
    static const S s[] = {
        {"snes-0000a001", "Block Tower", "snes", "Block Tower.sfc", "Puzzle", 1993, 2, Platform::SNES, 9, 31, 2, true},
        {"nes-0000a002", "Cave Runner", "nes", "Cave Runner.nes", "Action", 1988, 1, Platform::NES, 3, 12, 6, false},
        {"gba-0000a003", "Pocket Voyager", "gba", "Pocket Voyager.gba", "RPG", 2003, 1, Platform::GBA, 27, 40, 4, true},
        {"md-0000a004", "Turbo Falcon", "md", "Turbo Falcon.md", "Shooter", 1992, 2, Platform::MegaDrive, 0, 0, 0, false}};
    Library lib(p);
    Profile prof(p, g_sys.list[0].id);
    for (auto &x : s) {
        Game g; g.id = x.id; g.title = x.title; g.platform = x.pf; g.file = std::string(x.key) + "/" + x.file; g.genre = x.genre; g.year = x.year; g.players = x.players; g.publisher = "Beispiel Studio"; g.size = 1u << 20; g.edited = true; g.added = time(nullptr) - 86400 * 9;
        make_dirs(p.games() + "/" + x.key); write_file_atomic(p.games() + "/" + g.file, "sample");
        std::string art; if (read_file(kAssets + "/art/" + x.id + ".jpg", art)) { g.cover = g.id + ".jpg"; write_file_atomic(p.covers() + "/" + g.cover, art); }
        lib.upsert(g);
        auto &t = prof.stats(g.id); t.favorite = x.fav;
        if (x.launches) { t.seconds = uint64_t(x.hours) * 3600; t.launches = uint32_t(x.launches); t.last_played = time(nullptr) - x.days * 86400; }
    }
    prof.save();
    for (auto &i : all_platforms()) if (*i.core) write_file_atomic(emulator(i) ? p.emulators() + "/" + i.core + ".nro" : p.cores() + "/" + i.core + "_libretro_libnx.nro", "sample");
}

void close_app() { if (g_app) { g_app->stop(); g_app.reset(); } }

}

extern "C" {

EMSCRIPTEN_KEEPALIVE const char *vx_init(int german) {
    EmscriptenWebGLContextAttributes a; emscripten_webgl_init_context_attributes(&a);
    a.majorVersion = 2; a.alpha = a.depth = a.stencil = a.antialias = false; a.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
    auto c = emscripten_webgl_create_context("#screen", &a);
    if (c <= 0) return "WebGL 2";
    emscripten_webgl_make_context_current(c);
    if (!g_gfx.init(kAssets)) { g_out = g_gfx.error(); return g_out.c_str(); }
    g_sys.init(kAssets, german);
    seed();
    return "";
}

// cold: the console was switched on, otherwise the shell comes back from a game
EMSCRIPTEN_KEEPALIVE void vx_start(int cold) {
    close_app();
    g_sys.back(); g_sys.cold = cold; g_sys.power_request = 0;
    if (cold) { g_sys.paused = 0; if (g_sys.user.empty()) g_sys.user = g_sys.list[0].id; }
    g_app = std::make_unique<App>(g_sys, g_gfx, Paths{kRoot}, kAssets);
    g_app->start();
}

EMSCRIPTEN_KEEPALIVE void vx_stop() { close_app(); }
EMSCRIPTEN_KEEPALIVE void vx_home() { g_sys.events.push_back(Event::Home); }

// false: the shell handed over control, see vx_away()
EMSCRIPTEN_KEEPALIVE int vx_frame(double now, unsigned down, unsigned held, int touch, float tx, float ty, float scroll, int w, int h) {
    if (!g_app) return 1;
    Input in; in.down = down; in.held = held; in.touch = touch; in.tx = tx; in.ty = ty; in.scroll = scroll;
    if (g_app->frame(in, now, 0, 0, w, h)) return 1;
    close_app();
    return 0;
}

EMSCRIPTEN_KEEPALIVE const char *vx_away() { auto &a = g_sys.away; return reply({{"kind", a.kind}, {"title", a.title}, {"art", a.art}, {"detail", a.detail}}); }
EMSCRIPTEN_KEEPALIVE int vx_power() { int p = g_sys.power_request; g_sys.power_request = 0; return p; }
EMSCRIPTEN_KEEPALIVE int vx_pairing() { bool p = g_sys.pair_request; g_sys.pair_request = false; return p; }
// The next samples, 16 bit stereo at 48 kHz, at most 4096 frames. 0: silence
EMSCRIPTEN_KEEPALIVE const int16_t *vx_audio(int frames) {
    static int16_t b[4096 * 2];
    if (!g_sys.pull || frames > 4096) return nullptr;
    g_sys.pull(b, size_t(frames));
    return b;
}
EMSCRIPTEN_KEEPALIVE float vx_volume() { return g_sys.vol; }
EMSCRIPTEN_KEEPALIVE float vx_brightness() { return g_sys.light; }
EMSCRIPTEN_KEEPALIVE int vx_screen() { return g_app ? int(g_app->screen()) : -1; }

// Opens the store page with its server and queues a dropped file for import.
// 0: no profile chosen yet, so there is nobody to import for
EMSCRIPTEN_KEEPALIVE int vx_import(const char *path, const char *name, int disc, const char *system) {
    if (!g_app || g_app->screen() <= Screen::Profiles || !g_sys.wireless) return 0;
    g_app->test_store(g_app->screen() == Screen::Store ? StorePage::Downloads : StorePage::Install, true);
    WebImports::get().todo.push_back({path, name, disc != 0, platform_from_key(system)});
    return 1;
}
EMSCRIPTEN_KEEPALIVE const char *vx_question() { g_out = std::exchange(WebImports::get().answer, {}); return g_out.c_str(); }

}
