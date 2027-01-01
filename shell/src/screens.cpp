// SPDX-License-Identifier: GPL-2.0-only
// The screens, following assets/ui-concept.png.
#include "app.hpp"
#include <vertex/util.hpp>
#include <qrcodegen.h>
#include <algorithm>
#include <cmath>

namespace vertex {

namespace {
constexpr Color kText{.965f, .955f, 1, 1}, kDim{.690f, .665f, .790f, 1}, kFaint{.500f, .475f, .610f, 1};
constexpr Color kPanelTop{.082f, .058f, .150f, .80f}, kPanelBottom{.036f, .024f, .078f, .84f};
constexpr Color kGood{.32f, .90f, .47f, 1}, kWarn{1, .72f, .30f, 1}, kBad{1, .36f, .45f, 1};
constexpr float kLeftX = 96, kRightX = 1824;
constexpr Face M = Face::Medium, S = Face::SemiBold, B = Face::Bold;
}

// ---- building blocks ---------------------------------------------------

void App::panel(Rect r, float rad, float k) {
    g_.fill(r, rad, kPanelTop.alpha(k), kPanelBottom.alpha(k));
    g_.border(r, rad, 1.6f, light(.26f * k), accent(.16f * k));
}

void App::focus_frame(Rect r, float rad, float t, float press) {
    if (t < .01f) return;
    float o = 5 * t - 4 * press;
    g_.glow(r.grow(o), rad + o, 34, accent(.62f * t));
    g_.border(r.grow(o), rad + o, 3.4f, light(t), accent().mix(light(), .35f).alpha(t));
}

bool App::button(std::string_view id, Rect r, std::string_view label, uint32_t ic, bool primary, bool danger, bool a_glyph) {
    auto it = ui_.item(hash_id(id), r);
    Color base = danger ? kBad : accent();
    if (primary) { g_.fill(r, 18, base.mix({0, 0, 0, 1}, .28f), base.mix({0, 0, 0, 1}, .58f)); g_.inner_glow(r, 18, 26, base.alpha(.45f)); g_.border(r, 18, 2, base.mix({1, 1, 1, 1}, .45f).alpha(.9f), base.alpha(.75f)); g_.glow(r, 18, 20, base.alpha(.30f)); }
    else { g_.fill(r, 18, {.105f, .080f, .180f, .92f}, {.060f, .044f, .115f, .92f}); g_.border(r, 18, 1.6f, light(.30f), accent(.20f)); g_.fill(r, 18, base.alpha(.30f * it.t)); }
    focus_frame(r, 18, it.t, it.press);
    float size = 29, tw = g_.measure(S, size, label), iw = ic || a_glyph ? 50 : 0;
    float avail = r.w - 48 - iw; tw = std::min(tw, avail);
    float x = r.cx() - (tw + iw) / 2;
    if (a_glyph) key_glyph("A", x + 17, r.cy(), 17);
    else if (ic) g_.icon(ic, x + 17, r.cy(), 34, danger && !primary ? kBad : kText);
    g_.text_in(S, size, {x + iw, r.y, avail + 2, r.h}, label, danger && !primary ? kBad : kText);
    if (it.clicked) snd(1);
    return it.clicked;
}

bool App::icon_button(std::string_view id, Rect r, uint32_t ic, bool on) {
    auto it = ui_.item(hash_id(id), r);
    g_.fill(r, 18, {.105f, .080f, .180f, .92f}, {.060f, .044f, .115f, .92f});
    g_.border(r, 18, 1.6f, light(.30f), accent(.20f));
    g_.fill(r, 18, accent(.30f * it.t));
    focus_frame(r, 18, it.t, it.press);
    g_.icon(ic, r.cx(), r.cy(), 36, on ? light() : kText);
    if (it.clicked) snd(1);
    return it.clicked;
}

bool App::side_item(std::string_view id, Rect r, std::string_view label, uint32_t ic, bool sel) {
    auto it = ui_.item(hash_id(id), r);
    float s = ui_.anim(hash_id(id) + 7, sel ? 1.f : 0.f);
    if (s > .01f) { g_.fill_h(r, 16, accent().mix({0, 0, 0, 1}, .30f).alpha(.95f * s), accent().mix({0, 0, 0, 1}, .62f).alpha(.95f * s)); g_.border(r, 16, 2, light(.85f * s), accent(.8f * s)); g_.glow(r, 16, 18, accent(.25f * s)); }
    g_.fill(r, 16, accent(.16f * it.t * (1 - s)));
    focus_frame(r, 16, it.t, it.press);
    auto c = sel ? kText : kDim.mix(kText, it.t);
    g_.icon(ic, r.x + 42, r.cy(), 32, c);
    g_.text_in(sel ? S : M, 27, {r.x + 78, r.y, r.w - 92, r.h}, label, c);
    if (it.clicked) snd(1);
    return it.clicked;
}

std::string App::cover_key(const Game &g) const {
    if (!g.cover.empty()) return "file:" + paths_.covers() + "/" + g.cover;
    if (g.native()) { char b[40]; snprintf(b, sizeof b, "native:%016llx", static_cast<unsigned long long>(g.title_id)); return b; }
    return "";
}

// Optional wide artwork the user places next to the covers.
std::string App::hero_key(const Game &g) {
    for (auto *e : {"-hero.jpg", "-hero.png"}) {
        auto p = paths_.covers() + "/" + g.id + e;
        auto [it, fresh] = hero_exists_.try_emplace(p, false);
        if (fresh) it->second = exists(p);
        if (it->second) return "file:" + p;
    }
    return "";
}

void App::cover(const Game &g, Rect r, float rad, float a, bool label, bool crop) {
    auto key = cover_key(g);
    const Art *art = key.empty() ? nullptr : &tex_.get(key);
    float f = art && art->ready ? art->fade : 0;
    if (f < 1) {
        uint32_t h = hash_id(g.id);
        Color c = accent().mix(Color::hex(h & 1 ? 0x3A5BFF : 0xE0329C), float(h >> 8 & 63) / 160);
        g_.fill(r, rad, c.mix({.03f, .02f, .07f, 1}, .52f).alpha(a), c.mix({.02f, .012f, .05f, 1}, .86f).alpha(a));
        g_.border(r, rad, 1.6f, light(.34f * a), accent(.16f * a));
        if (label) {
            float k = std::min(1.f, r.h / 300);
            g_.icon(g.native() ? icon::gamepad_2_ : icon::joystick_, r.cx(), r.y + r.h * .28f, 62 * k, light(.85f * a));
            auto lines = g_.wrap(S, 28 * k, g.title, r.w - 36, 3);
            float y = r.y + r.h * .56f;
            for (auto &l : lines) { g_.text(S, 28 * k, r.cx(), y, l, kText.alpha(a), Align::Center); y += 35 * k; }
            g_.text(M, 21 * k, r.cx(), r.b() - 20 * k, info(g.platform).short_name, kDim.alpha(a), Align::Center);
        }
    }
    if (f > 0) {
        float ia = float(art->tex.w) / float(art->tex.h), ra = r.w / r.h;
        if (crop || std::max(ia / ra, ra / ia) < 1.22f) g_.image(art->tex, r, rad, a * f, crop ? .3f : .5f);
        else {
            g_.image(art->blur, r, rad, a * f);
            g_.fill(r, rad, {0, 0, 0, .28f * a * f});
            float k = std::min(r.w / float(art->tex.w), r.h / float(art->tex.h)), w = float(art->tex.w) * k, h = float(art->tex.h) * k;
            g_.image(art->tex, {r.cx() - w / 2, r.cy() - h / 2, w, h}, ia > ra ? 0 : 0, a * f);
        }
        g_.border(r, rad, 1.6f, {1, 1, 1, .16f * a * f}, {1, 1, 1, .06f * a * f});
    }
}

// Wide artwork if there is one, otherwise a stage built from the cover.
void App::hero_art(const Game &g, Rect r, float rad, float size) {
    if (auto hk = hero_key(g); !hk.empty()) {
        auto &h = tex_.get(hk);
        if (h.ready) { g_.image(h.tex, r, rad, h.fade, .35f); g_.fill_h({r.x, r.y, r.w * .62f, r.h}, rad, {.012f, .008f, .035f, .92f}, {.012f, .008f, .035f, 0}); return; }
    }
    auto key = cover_key(g);
    const Art *art = key.empty() ? nullptr : &tex_.get(key);
    if (art && art->ready) {
        g_.image(art->blur, r, rad, art->fade);
        g_.fill_h(r, rad, {.012f, .008f, .035f, .90f}, {.012f, .008f, .035f, .30f});
    }
    if (size <= 0) return;
    float w = size, h = size;
    if (art && art->ready) { float a = float(art->tex.w) / float(art->tex.h); if (a > 1) h = w / a; else w = h * a; }
    Rect c{r.r() - w - (r.h - size) / 2 - 30, r.cy() - h / 2, w, h};
    g_.glow(c, 26, 90, accent(.30f));
    g_.shadow(c, 26, 46, .75f);
    cover(g, c, 26);
}

void App::avatar(const std::string &u, float cx, float cy, float rad, float corner) {
    Rect r{cx - rad, cy - rad, 2 * rad, 2 * rad};
    if (u != "guest" && !u.empty()) {
        auto &a = tex_.get("user:" + u);
        if (a.ready) { g_.image(a.tex, r, corner, a.fade); g_.border(r, corner, 1.6f, {1, 1, 1, .22f}); return; }
    }
    g_.fill(r, corner, accent().mix({1, 1, 1, 1}, .10f).alpha(.55f), accent().mix({0, 0, 0, 1}, .55f).alpha(.75f));
    g_.border(r, corner, 1.6f, light(.4f));
    g_.icon(icon::user_, cx, cy, rad * 1.15f, kText);
}

void App::chip(float x, float y, std::string_view t, Color c) {
    float w = g_.measure(S, 21, t) + 28;
    g_.fill({x, y, w, 36}, 11, c.alpha(.20f)); g_.border({x, y, w, 36}, 11, 1.4f, c.alpha(.6f));
    g_.text_in(S, 21, {x, y, w, 36}, t, c.mix({1, 1, 1, 1}, .45f), Align::Center);
}

void App::toggle(float x, float cy, bool on, Id id) {
    float t = ui_.anim(id ^ 0x77u, on ? 1.f : 0.f);
    Rect r{x, cy - 19, 70, 38};
    g_.fill(r, 19, Color{.20f, .17f, .29f, 1}.mix(accent(), t));
    if (on) g_.glow(r, 19, 14, accent(.4f * t));
    g_.circle(x + 19 + 32 * t, cy, 14, {1, 1, 1, 1});
}

void App::key_glyph(std::string_view k, float cx, float cy, float rad) {
    float w = g_.measure(B, rad * 1.15f, k), hw = std::max(rad, w / 2 + rad * .5f);
    g_.fill({cx - hw, cy - rad, 2 * hw, 2 * rad}, rad, kText);
    g_.text(B, rad * 1.15f, cx, cy + rad * .41f, k, {.06f, .03f, .13f, 1}, Align::Center);
}

void App::hint_bar(const std::vector<std::pair<const char *, std::string>> &h) {
    if (!ui_.active()) return;             // an overlay brings its own hints
    float x = kRightX;
    for (size_t i = h.size(); i--;) {
        x -= g_.measure(M, 24, h[i].second);
        g_.text(M, 24, x, 1044, h[i].second, kDim);
        float hw = std::max(16.f, g_.measure(B, 18.4f, h[i].first) / 2 + 8);
        x -= hw + 12;
        key_glyph(h[i].first, x, 1036, 16);
        x -= hw + 32;
    }
}

void App::empty_state(Rect r, uint32_t ic, std::string_view t, std::string_view x) {
    g_.glow({r.cx() - 50, r.cy() - 150, 100, 100}, 50, 90, accent(.35f));
    g_.icon(ic, r.cx(), r.cy() - 100, 92, light());
    g_.text(B, 36, r.cx(), r.cy(), t, kText, Align::Center);
    float y = r.cy() + 48;
    for (auto &l : g_.wrap(M, 26, x, std::min(r.w - 80, 900.f), 4)) { g_.text(M, 26, r.cx(), y, l, kDim, Align::Center); y += 38; }
}

void App::logo(float cx, float cy, float w, float a) { if (logo_) { float h = w * float(logo_.h) / float(logo_.w); g_.image(logo_, {cx - w / 2, cy - h / 2, w, h}, 0, a); } }

// Rows on panels. Rows with the same group share one panel.
void App::rows(std::string_view id, Rect area, std::vector<Row> &v) {
    constexpr float kGap = 26;
    auto height = [&](const Row &r) { return r.note.empty() ? 84.f : 112.f; };
    float total = 0;
    for (size_t i = 0; i < v.size(); i++) total += height(v[i]) + (i && v[i].group != v[i - 1].group ? kGap : 0);
    float fy = 0, fh = 0, y = 0;
    for (size_t i = 0; i < v.size(); i++) {
        if (i && v[i].group != v[i - 1].group) y += kGap;
        if (ui_.is_focused(hash_id(std::string(id) + std::to_string(i)))) { fy = y; fh = height(v[i]); }
        y += height(v[i]);
    }
    float sc = ui_.scroll_to(hash_id(id), area, fy, fh, total);
    g_.push_clip(area.grow(12));
    y = area.y - sc;
    for (size_t i = 0; i < v.size();) {
        size_t e = i; float h = 0;
        while (e < v.size() && v[e].group == v[i].group) h += height(v[e++]);
        if (y < area.b() && y + h > area.y) panel({area.x, y, area.w, h}, 22);
        for (; i < e; i++) {
            auto &r = v[i];
            float rh = height(r);
            Rect rr{area.x, y, area.w, rh};
            auto key = std::string(id) + std::to_string(i);
            auto it = ui_.item(hash_id(key), rr, true);
            if (rr.b() > area.y - 20 && rr.y < area.b() + 20) {
                Rect f = {rr.x + 6, rr.y + 5, rr.w - 12, rr.h - 10};
                g_.fill(f, 17, accent(.20f * it.t));
                if (it.t > .01f) { g_.border(f, 17, 2.6f, light(it.t), accent(it.t)); g_.glow(f, 17, 22, accent(.35f * it.t)); }
                if (i + 1 < e) g_.line(rr.x + 28, rr.r() - 28, rr.b(), {1, 1, 1, .075f});
                float ly = r.note.empty() ? rr.cy() : rr.y + 40;
                float vw = r.kind == Row::Slider ? 420 : r.kind == Row::Toggle ? 80 : std::min(rr.w * .55f, g_.measure(M, 26, r.value) + 4);
                float right = rr.r() - 34;
                g_.text_in(S, 27, {rr.x + 34, ly - 24, rr.w - 110 - vw, 48}, r.label, kText);
                if (!r.note.empty()) g_.text_in(M, 22, {rr.x + 34, ly + 14, rr.w - 110 - (r.kind == Row::Info || r.kind == Row::Action ? 0 : vw), 44}, r.note, kDim);
                if (r.kind == Row::Toggle) toggle(right - 70, rr.cy(), r.on, hash_id(key));
                else if (r.kind == Row::Slider) {
                    Rect t{right - 400, rr.cy() - 6, 400, 12};
                    float val = r.slider;
                    if (ui_.slide(hash_id(key), t, val) && r.set) r.set(val);
                    g_.fill(t, 6, {.20f, .17f, .29f, 1});
                    g_.fill_h({t.x, t.y, std::max(12.f, t.w * val), t.h}, 6, accent(), light());
                    g_.circle(t.x + t.w * val, t.cy(), 17, kText);
                } else {
                    if (r.kind == Row::Action) { g_.icon(icon::chevron_right_, right - 8, ly, 30, kDim.mix(kText, it.t)); right -= 36; }
                    if (r.swatch) { g_.circle(right - 16, ly, 16, Color::hex(r.swatch)); if (r.on) g_.border({right - 38, ly - 22, 44, 44}, 22, 3, kText); right -= 52; }
                    g_.text_in(M, 26, {right - vw, ly - 24, vw, 48}, r.value, kDim, Align::Right);
                }
            }
            if (it.clicked && r.act) { snd(1); auto act = r.act; act(); g_.pop_clip(); return; }
            y += rh;
        }
        y += kGap;
    }
    g_.pop_clip();
    if (total > area.h) {
        float k = area.h / total;
        g_.fill({area.r() + 14, area.y + sc * k, 5, area.h * k}, 2.5f, light(.45f));
    }
}

// ---- top bar -----------------------------------------------------------

void App::top_bar(int tab) {
    logo(kLeftX + 96, 76, 196);
    struct T { const char *id, *de, *en; uint32_t ic; Screen s; };
    static const T tabs[] = {{"t-home", "Home", "Home", icon::house_, Screen::Home}, {"t-games", "Spiele", "Games", icon::gamepad_2_, Screen::Library}, {"t-album", "Album", "Album", icon::image_, Screen::Album},
                             {"t-store", "Store", "Store", icon::store_, Screen::Store}, {"t-apps", "Apps", "Apps", icon::layout_grid_, Screen::Apps}, {"t-set", "Einstellungen", "Settings", icon::settings_, Screen::Settings}};
    constexpr int n = int(std::size(tabs));
    float x = 318;
    for (int i = 0; i < n; i++) {
        auto &t = tabs[i];
        auto *label = L(t.de, t.en);
        float w = g_.measure(S, 25, label) + 76;
        Rect r{x, 44, w, 64};
        auto it = ui_.item(hash_id(t.id), r);
        float s = ui_.anim(hash_id(t.id) + 7, i == tab ? 1.f : 0.f);
        if (s > .01f) { g_.fill(r, 17, accent().mix({0, 0, 0, 1}, .22f).alpha(s), accent().mix({0, 0, 0, 1}, .55f).alpha(s)); g_.border(r, 17, 2, light(.9f * s), accent(s)); g_.glow(r, 17, 24, accent(.38f * s)); }
        focus_frame(r, 17, it.t, it.press);
        auto c = i == tab ? kText : kDim.mix(kText, it.t);
        g_.icon(t.ic, x + 32, r.cy(), 29, c);
        g_.text(S, 25, x + 56, r.cy() + 9.f, label, c);
        if (t.s == Screen::Store && (upd_ == Upd::Available || upd_ == Upd::Received)) { g_.circle(r.r() - 12, r.y + 14, 9, light()); g_.glow({r.r() - 21, r.y + 5, 18, 18}, 9, 12, accent(.8f)); }
        if (it.clicked && i != tab) { snd(1); go(t.s); }
        x += w + 6;
    }
    if (ui_.pressed(kL)) { snd(0); go(tabs[(tab + n - 1) % n].s); }
    if (ui_.pressed(kR)) { snd(0); go(tabs[(tab + 1) % n].s); }
    // profile and quick menu (power, brightness, flight mode), right aligned
    {
        Rect r{kRightX - 64, 44, 64, 64};
        auto it = ui_.item(hash_id("t-user"), r);
        avatar(user_, r.cx(), r.cy(), 29, 17);
        focus_frame(r, 19, it.t, it.press);
        if (it.clicked) { snd(1); go(Screen::Profiles); }
    }
    if (icon_button("t-cc", {kRightX - 64 - 76, 44, 64, 64}, icon::sliders_horizontal_)) open_cc_ = true;
    // status
    float r = kRightX - 64 - 76 - 24;
    auto bat = std::to_string(st_.battery) + " %";
    r -= g_.text(S, 25, r, 85, bat, st_.battery < 15 && !st_.charging ? kBad : kText, Align::Right) + 30;
    g_.icon(st_.charging ? icon::battery_charging_ : st_.battery > 75 ? icon::battery_full_ : st_.battery > 30 ? icon::battery_medium_ : icon::battery_low_, r, 76, 36, st_.battery < 15 && !st_.charging ? kBad : kText);
    r -= 50;
    g_.icon(!st_.wireless_enabled ? icon::plane_ : st_.online ? st_.wired ? icon::globe_ : icon::wifi_ : icon::wifi_off_, r, 75, 31, st_.online ? kText : kFaint);
    r -= 34;
    r -= g_.text(S, 26, r, 85, clock(), kText, Align::Right) + 26;
    if (web_ && web_->running()) g_.icon(web_->busy() ? icon::download_ : icon::globe_, r, 75, 28, kGood);
    if (ui_.pressed(kPlus)) open_cc_ = true;
}

// ---- boot, login, profiles ---------------------------------------------

void App::draw_boot(double now, int w, int h) {
    float p = progress_;
    bool data = loaded_;
    if (data) {
        // Last real step: the artwork of the first screen.
        if (!seen_rev_) { requery(); queue_covers(); if (auto u = !return_user_.empty() ? return_user_ : sys_.last_user(); !u.empty() && !sys_.cold_start() && (u == "guest" || std::any_of(users_.begin(), users_.end(), [&](auto &x) { return x.id == u; }))) select_user(u); }
        size_t n = std::min<size_t>(recent_.size(), 5), done = 0;
        for (size_t i = 0; i < n; i++) { auto k = cover_key(recent_[i]); if (k.empty()) { done++; continue; } auto &a = tex_.get(k); done += a.ready || a.failed; }
        for (auto &u : users_) tex_.get("user:" + u.id);
        p = n ? .85f + .15f * float(done) / float(n) : 1.f;
    }
    Screen next = profile_ ? Screen::Home : Screen::Login;
    if (boot_ok_) {
        if (boot_.fading()) {
            // The next screen is already there; the animation fades over it.
            if (next == Screen::Login) { g_.background(now, 1, accent()); draw_login(); } else draw_home();
            g_.flush();
        }
        g_.end();
        boot_.render(now, std::min(p, data ? 1.f : .99f), w, h);
        if (boot_.time() > 0) audio_.boot_rise(boot_.time());
        if (boot_.time() >= boot_.kImpactTime - Audio::kLatency) audio_.boot_hit();
        bool fin = boot_.finished();
        if (fin) audio_.boot_end();
        g_.resume();
        if (fin) { boot_.shutdown(); boot_ok_ = false; go(next); enter_ = 1; }
        return;
    }
    if (sys_.cold_start()) {
        logo(960, 470, 900);
        float s = ui_.anim(hash_id("boot"), p, 10);
        g_.text(M, 27, 960, 700, L("System wird gestartet …", "Starting system …"), kDim, Align::Center);
        g_.fill({680, 740, 560, 10}, 5, {1, 1, 1, .10f});
        g_.fill_h({680, 740, std::max(10.f, 560 * s), 10}, 5, accent(), light());
        if (s >= .999f) go(next);
    } else if (p >= 1) go(next);
}

void App::joycon(Rect r, bool left, float glow) {
    float in = left ? r.r() : r.x, d = left ? 1.f : -1.f;
    auto px = [&](float f) { return left ? r.x + r.w * f : r.r() - r.w * f; };
    g_.push_clip({left ? r.x - 80 : in - 26, r.y - 80, r.w + 106, r.h + 160});
    // rail behind the body
    Rect rail{left ? in - 6 : in - 16, r.y + 44, 22, r.h - 88};
    g_.fill(rail, 8, {.075f, .040f, .150f, 1}, accent().mix({0, 0, 0, 1}, .62f)); g_.border(rail, 8, 1.6f, light(.35f), light(.7f));
    g_.pop_clip();
    // body: outer side round, inner side straight
    g_.push_clip({left ? r.x - 80 : in, r.y - 80, r.w + 80, r.h + 160});
    Rect b{left ? r.x : r.x - r.w, r.y, r.w * 2, r.h};
    g_.glow(b, r.w * .82f, 70, accent(.20f * glow));
    g_.fill(b, r.w * .82f, {.040f, .024f, .085f, .98f}, accent().mix({.02f, .01f, .06f, 1}, .60f));
    g_.inner_glow(b, r.w * .82f, 60, accent(.30f));
    g_.border(b, r.w * .82f, 2.4f, light(.45f), light(.95f));
    g_.pop_clip();
    g_.fill({in - 1.2f, r.y, 2.4f, r.h}, 1, light(.35f), light(.95f));
    auto stick = [&](float x, float y) { g_.circle(x, y, 46, {.015f, .010f, .035f, 1}); g_.border({x - 46, y - 46, 92, 92}, 46, 2.4f, light(.55f), accent(.35f)); g_.fill({x - 32, y - 32, 64, 64}, 32, {.090f, .062f, .160f, 1}, {.030f, .020f, .065f, 1}); };
    auto pad = [&](float x, float y) { for (auto [dx, dy] : {std::pair{0, -1}, {0, 1}, {-1, 0}, {1, 0}}) { float cx = x + float(dx) * 43, cy = y + float(dy) * 43; g_.fill({cx - 20, cy - 20, 40, 40}, 20, {.050f, .034f, .100f, 1}, {.018f, .012f, .042f, 1}); g_.border({cx - 20, cy - 20, 40, 40}, 20, 1.6f, light(.42f), accent(.25f)); } };
    float sx = px(.52f);
    if (left) { stick(sx, r.y + r.h * .25f); pad(sx, r.y + r.h * .52f); } else { pad(sx, r.y + r.h * .25f); stick(sx, r.y + r.h * .53f); }
    float mx = in - d * 34, my = r.y + 58;
    g_.fill({mx - 13, my - 3, 26, 6}, 3, light(.55f));
    if (!left) g_.fill({mx - 3, my - 13, 6, 26}, 3, light(.55f));
    if (left) { g_.fill({sx + 18, r.y + r.h * .72f, 34, 34}, 8, {.05f, .034f, .1f, 1}); g_.border({sx + 18, r.y + r.h * .72f, 34, 34}, 8, 1.6f, light(.4f)); }
    else { g_.circle(sx - 36, r.y + r.h * .72f + 17, 18, {.05f, .034f, .1f, 1}); g_.border({sx - 54, r.y + r.h * .72f - 1, 36, 36}, 18, 1.6f, light(.4f)); }
}

void App::draw_login() {
    float g = .75f + .25f * std::sin(float(std::fmod(now_, 6.2832)) * 1.4f);
    joycon({118, 190, 250, 640}, true, g);
    joycon({1552, 190, 250, 640}, false, g);
    logo(960, 236, 620);
    g_.text(B, 58, 960, 456, L("Willkommen zurück", "Welcome back"), kText, Align::Center);
    g_.text(M, 29, 960, 512, L("Melde dich an oder wähle dein Profil.", "Sign in or choose your profile."), kDim, Align::Center);
    auto big = [&](const char *id, float y, const char *label, uint32_t ic, bool chevron) {
        Rect r{496, y, 928, 118};
        auto it = ui_.item(hash_id(id), r);
        g_.fill(r, 24, {.095f, .066f, .170f, .90f}, {.052f, .034f, .105f, .90f});
        g_.border(r, 24, 1.8f, light(.24f), accent(.16f));
        if (it.t > .01f) { g_.fill_h(r, 24, accent(.40f * it.t), accent(.14f * it.t)); }
        focus_frame(r, 24, it.t, it.press);
        g_.circle(r.x + 78, r.cy(), 38, Color{.16f, .11f, .27f, 1}.mix(accent().mix({0, 0, 0, 1}, .2f), it.t));
        g_.icon(ic, r.x + 78, r.cy(), 42, kText);
        g_.text(S, 34, r.x + 146, r.cy() + 12, label, kText);
        if (chevron) g_.icon(icon::chevron_right_, r.r() - 60, r.cy(), 42, kDim.mix(kText, it.t));
        if (it.clicked) snd(1);
        return it.clicked;
    };
    if (big("login", 584, L("Profil auswählen", "Choose profile"), icon::user_, true)) go(Screen::Profiles);
    if (big("guest", 726, L("Gastmodus", "Guest mode"), icon::users_, false)) { select_user("guest"); go(Screen::Home); }
    hint_bar({{"A", L("Auswählen", "Select")}});
    if (ui_.pressed(kPlus)) open_cc_ = true;
}

void App::draw_profiles() {
    logo(kLeftX + 118, 76, 246);
    float r = kRightX;
    auto bat = std::to_string(st_.battery) + " %";
    r -= g_.text(S, 26, r, 85, bat, kText, Align::Right) + 34; g_.icon(st_.charging ? icon::battery_charging_ : icon::battery_full_, r, 76, 38, kText); r -= 58;
    g_.icon(st_.online ? icon::wifi_ : icon::wifi_off_, r, 75, 33, kText); r -= 40; g_.text(S, 27, r, 85, clock(), kText, Align::Right);
    g_.text(B, 68, 960, 262, L("Wer spielt?", "Who is playing?"), kText, Align::Center);
    struct P { std::string id, name; uint32_t ic; };
    std::vector<P> v;
    for (auto &u : users_) v.push_back({u.id, u.name, 0});
    v.push_back({"guest", L("Gast", "Guest"), icon::users_});
    v.push_back({"+", L("Neuer Benutzer", "New user"), icon::plus_});
    float cw = 300, gap = 44, total = float(v.size()) * (cw + gap) - gap, view = 1728;
    float off = 0;
    for (size_t i = 0; i < v.size(); i++) if (ui_.is_focused(hash_id("p" + v[i].id))) off = float(i) * (cw + gap);
    float x = 960 - total / 2;
    if (total > view) x = kLeftX - ui_.anim(hash_id("pscroll"), std::clamp(off - view / 2 + cw / 2, 0.f, total - view));
    auto last = sys_.last_user();
    for (auto &p : v) {
        if (p.id == last) ui_.default_focus(hash_id("p" + p.id));
        Rect c{x, 356, cw, 400};
        auto it = ui_.item(hash_id("p" + p.id), c);
        c = c.grow(8 * it.t - 6 * it.press);
        panel(c, 30);
        if (it.t > .01f) { g_.fill(c, 30, accent(.36f * it.t), accent(.10f * it.t)); g_.inner_glow(c, 30, 50, accent(.35f * it.t)); }
        focus_frame(c, 30, it.t);
        if (p.ic) { g_.circle(c.cx(), c.y + 152, 78, accent().mix({0, 0, 0, 1}, p.id == "+" ? .60f : .42f)); g_.border({c.cx() - 78, c.y + 74, 156, 156}, 78, 2, light(.5f)); g_.icon(p.ic, c.cx(), c.y + 152, 78, kText); }
        else avatar(p.id, c.cx(), c.y + 152, 88, 26);
        g_.text_in(S, 33, {c.x + 20, c.y + 262, c.w - 40, 56}, p.name, kText, Align::Center);
        if (p.id == last) { g_.icon(icon::crown_, c.x + 40, c.y + 40, 30, kWarn); }
        g_.text(M, 23, c.cx(), c.y + 346, p.id == "guest" ? L("Ohne Spielstand-Profil", "No save profile") : p.id == "+" ? L("Konto hinzufügen", "Add account") : p.id == last ? L("Zuletzt aktiv", "Last active") : L("Konsolenprofil", "Console profile"), kFaint.mix(kDim, it.t), Align::Center);
        if (it.clicked) { snd(1); if (p.id == "+") open_external(External::AddUser); else { select_user(p.id); go(Screen::Home); } }
        x += cw + gap;
    }
    if (ui_.pressed(kY)) open_external(External::UserPage);
    if (ui_.pressed(kB) ) { snd(2); go(profile_ ? Screen::Home : Screen::Login); }
    if (ui_.pressed(kPlus)) open_cc_ = true;
    float hx = 960 - 230;
    key_glyph("A", hx, 868, 22); g_.text(S, 29, hx + 38, 878, L("Auswählen", "Select"), kText);
    hx += 270; key_glyph("Y", hx, 868, 22); g_.text(S, 29, hx + 38, 878, L("Verwalten", "Manage"), kText);
}

// ---- home --------------------------------------------------------------

void App::draw_home() {
    top_bar(0);
    Rect hero{kLeftX, 158, kRightX - kLeftX, 566};
    if (recent_.empty()) {
        panel(hero, 32);
        g_.inner_glow(hero, 32, 120, accent(.22f));
        g_.text(B, 58, 180, 330, L("Deine Bibliothek ist noch leer", "Your library is still empty"), kText);
        float ty = 392;
        for (auto &l : g_.wrap(M, 29, L("Lade Spiele im Browser von deinem PC auf die Konsole. VERTEX erkennt das System automatisch und legt alles richtig ab.", "Send games from your PC to the console with a browser. VERTEX recognises the system and files everything correctly."), 900, 3)) { g_.text(M, 29, 180, ty, l, kDim); ty += 42; }
        ui_.default_focus(hash_id("h-play"));
        if (button("h-play", {180, 560, 420, 86}, L("Spiele installieren", "Install games"), icon::download_, true)) { store_page_ = StorePage::Install; go(Screen::Store); return; }
        if (auto t = hidden_hint(); !t.empty()) g_.text(M, 24, 180, 694, t, kFaint);
        g_.icon(icon::gamepad_2_, 1500, 440, 260, accent(.55f));
        hint_bar({{"L/R", L("Bereich", "Section")}, {"+", L("Schnellmenü", "Quick menu")}, {"A", L("Auswählen", "Select")}});
        return;
    }
    // The hero follows the focused tile.
    size_t n = std::min<size_t>(recent_.size(), 4);
    for (size_t i = 0; i < n; i++) if (ui_.is_focused(hash_id("tile" + std::to_string(i)))) hero_id_ = recent_[i].id;
    auto hit = std::find_if(recent_.begin(), recent_.end(), [&](auto &g) { return g.id == hero_id_; });
    const Game &g = hit == recent_.end() ? recent_[0] : *hit;
    if (hero_id_ != g.id) hero_id_ = g.id;
    static std::string shown;
    if (shown != g.id) { shown = g.id; ui_.snap(hash_id("herofade"), .0f); }
    float hf = ui_.anim(hash_id("herofade"), 1, 9);

    g_.fill(hero, 32, {.050f, .032f, .100f, 1}, {.022f, .014f, .050f, 1});
    g_.set_opacity(hf * enter_);
    hero_art(g, hero, 32, 430);
    float ty = 300;
    auto lines = g_.wrap(B, 70, g.title, 940, 2);
    if (lines.size() == 1) ty = 350;
    for (auto &l : lines) { g_.text(B, 70, 180, ty, l, kText); ty += 82; }
    ty -= 26;
    float cx = 180;
    chip(cx, ty - 24, info(g.platform).short_name, light());
    cx += g_.measure(S, 21, info(g.platform).short_name) + 46;
    std::string meta = running(g) ? L("Läuft im Hintergrund", "Running in the background") : "";
    if (meta.empty() && profile_) { auto &s = profile_->stats(g.id); meta = s.last_played ? when(s.last_played) + "  •  " + play_time(s.seconds) : g.genre.empty() ? L("Noch nicht gespielt", "Not played yet") : g.genre; }
    g_.text(M, 26, cx, ty + 3, meta, kDim.mix(kText, .4f));
    g_.set_opacity(enter_);
    g_.border(hero, 32, 2, light(.42f), accent(.32f));
    ui_.default_focus(hash_id("h-play"));
    bool running = this->running(g);
    auto gid = g.id;
    if (button("h-play", {180, 588, 290, 86}, running ? L("Fortsetzen", "Resume") : L("Spielen", "Play"), 0, true, false, true)) { play(gid); return; }
    if (button("h-info", {498, 588, 240, 86}, "Details", icon::info_)) { open_details(gid); return; }

    g_.text(S, 31, kLeftX, 786, L("Zuletzt gespielt", "Recently played"), kText);
    float tw = (kRightX - kLeftX - 4 * 26) / 5.f, x = kLeftX;
    for (size_t i = 0; i < n; i++) {
        auto id = "tile" + std::to_string(i);
        Rect r{x, 810, tw, 180};
        auto it = ui_.item(hash_id(id), r);
        r = r.grow(5 * it.t - 5 * it.press);
        cover(recent_[i], r, 22, 1, false, true);
        if (cover_key(recent_[i]).empty()) g_.text_in(S, 27, {r.x + 20, r.y, r.w - 40, r.h}, recent_[i].title, kText, Align::Center);
        if (this->running(recent_[i])) { g_.fill({r.x + 14, r.y + 14, 44, 44}, 22, {0, 0, 0, .65f}); g_.icon(icon::play_, r.x + 37, r.y + 36, 24, kGood); }
        focus_frame(r, 22, it.t);
        if (it.clicked) { snd(1); auto t = recent_[i].id; if (ui_.using_touch()) open_details(t); else play(t); return; }
        x += tw + 26;
    }
    Rect more{kLeftX + 4 * (tw + 26), 810, tw, 180};
    auto it = ui_.item(hash_id("more"), more);
    g_.fill(more, 22, accent().mix({0, 0, 0, 1}, .55f).alpha(.75f), accent().mix({0, 0, 0, 1}, .80f).alpha(.75f));
    g_.border(more, 22, 1.8f, light(.45f), accent(.35f));
    g_.fill(more, 22, accent(.25f * it.t));
    focus_frame(more, 22, it.t, it.press);
    float mw = g_.measure(S, 32, L("Mehr", "More"));
    g_.icon(icon::plus_, more.cx() - mw / 2 - 12, more.cy(), 36, kText); g_.text(S, 32, more.cx() - mw / 2 + 16, more.cy() + 11, L("Mehr", "More"), kText);
    if (it.clicked) { snd(1); vendor_ = 0; go(Screen::Library); return; }
    if (ui_.pressed(kX)) { open_details(gid); return; }
    if (ui_.pressed(kB)) { ui_.focus(hash_id("h-play")); }
    hint_bar({{"L/R", L("Bereich", "Section")}, {"+", L("Schnellmenü", "Quick menu")}, {"X", "Details"}, {"A", ui_.focused() == hash_id("more") ? L("Öffnen", "Open") : L("Spielen", "Play")}});
}

// ---- library -----------------------------------------------------------

void App::draw_library() {
    top_bar(1);
    struct V { const char *de, *en; uint32_t ic; };
    static const V tabs[] = {{"Alle Spiele", "All games", icon::layout_grid_}, {"Favoriten", "Favourites", icon::star_}, {"Switch", "Switch", icon::gamepad_2_}, {"Nintendo", "Nintendo", icon::gamepad_}, {"PlayStation", "PlayStation", icon::disc_3_}, {"Sega", "Sega", icon::joystick_}, {"Arcade", "Arcade", icon::trophy_}, {"Weitere", "Other", icon::ellipsis_}};
    Rect strip{kLeftX, 148, 1504, 72};
    panel(strip, 20, .8f);
    float total = 0, ws[8];
    for (int i = 0; i < 8; i++) total += ws[i] = g_.measure(S, 24, L(tabs[i].de, tabs[i].en)) + 74;
    float extra = (strip.w - 12 - total) / 8, x = strip.x + 6;
    for (int i = 0; i < 8; i++) {
        auto id = "v" + std::to_string(i);
        Rect r{x, strip.y + 6, ws[i] + extra - 4, 60};
        auto it = ui_.item(hash_id(id), r);
        float s = ui_.anim(hash_id(id) + 7, vendor_ == i ? 1.f : 0.f);
        if (s > .01f) { g_.fill(r, 15, accent().mix({0, 0, 0, 1}, .22f).alpha(s), accent().mix({0, 0, 0, 1}, .55f).alpha(s)); g_.border(r, 15, 2, light(.9f * s), accent(s)); g_.glow(r, 15, 20, accent(.32f * s)); }
        focus_frame(r, 15, it.t, it.press);
        auto c = vendor_ == i ? kText : kDim.mix(kText, it.t);
        float w = g_.measure(S, 24, L(tabs[i].de, tabs[i].en)) + 38, tx = r.cx() - w / 2;
        g_.icon(tabs[i].ic, tx + 13, r.cy(), 27, c);
        g_.text(S, 24, tx + 38, r.cy() + 8.6f, L(tabs[i].de, tabs[i].en), c);
        if (it.clicked) { snd(1); vendor_ = i; requery(); }
        x += r.w + 4;
    }
    auto search = [this] { keyboard(L("Suche", "Search"), search_, [this](const std::string &s) { search_ = s; requery(); }); };
    if (icon_button("l-search", {1640, 148, 84, 72}, icon::search_, !search_.empty())) search();
    if (icon_button("l-sort", {1740, 148, 84, 72}, icon::arrow_up_down_)) {
        auto o = [&](SortBy s, const char *l) { return Option{l, [this, s] { sort_ = s; requery(); }, sort_ == s ? icon::check_ : 0u, false}; };
        ask({L("Sortieren nach", "Sort by"), "", {o(SortBy::Recent, L("Zuletzt gespielt", "Recently played")), o(SortBy::Title, L("Name", "Name")), o(SortBy::PlayTime, L("Spielzeit", "Play time")), o(SortBy::Added, L("Hinzugefügt", "Date added"))}, icon::arrow_up_down_});
    }
    if (ui_.pressed(kY)) search();
    if (ui_.pressed(kZL)) { vendor_ = (vendor_ + 7) % 8; requery(); snd(0); }
    if (ui_.pressed(kZR)) { vendor_ = (vendor_ + 1) % 8; requery(); snd(0); }
    if (ui_.pressed(kB)) { snd(2); if (!search_.empty()) { search_.clear(); requery(); } else { go(Screen::Home); return; } }

    Rect view{kLeftX, 250, 1728, 752};
    if (games_.empty()) {
        if (!search_.empty()) empty_state(view, icon::search_, L("Nichts gefunden", "Nothing found"), std::string(L("Kein Spiel passt zu „", "No game matches “")) + search_ + (de_ ? "“." : "”."));
        else if (vendor_ == 1) empty_state(view, icon::star_, L("Noch keine Favoriten", "No favourites yet"), L("Drücke in der Bibliothek X oder auf der Spielseite den Stern.", "Press X in the library or the star on a game page."));
        else empty_state(view, icon::gamepad_2_, L("Noch keine Spiele", "No games yet"), L("Unter Store, Spiele installieren lädst du Spiele vom PC auf die Konsole.", "Use Store, Install games to send games from your PC to the console."));
        if (auto t = hidden_hint(); !t.empty() && search_.empty() && (vendor_ == 0 || vendor_ == 2)) g_.text(M, 24, view.cx(), 800, t + L(". Einblenden: Einstellungen, Spiele & Emulatoren", ". Show them: Settings, Games & emulators"), kFaint, Align::Center);
        hint_bar({{"L/R", L("Bereich", "Section")}, {"ZL/ZR", L("System", "System")}, {"B", L("Zurück", "Back")}});
        return;
    }
    constexpr int kCols = 5;
    constexpr float kGap = 32;
    float cw = (view.w - kGap * (kCols - 1)) / kCols, row = cw + 92;
    int focus = -1;
    for (size_t i = 0; i < games_.size(); i++) if (ui_.is_focused(hash_id("g" + games_[i].id))) focus = int(i);
    ui_.default_focus(hash_id("g" + games_[0].id));
    float content = float((games_.size() + kCols - 1) / kCols) * row;
    float sc = ui_.scroll_to(hash_id("grid" + std::to_string(vendor_)), view, float(std::max(0, focus) / kCols) * row, row, content, 14);
    g_.push_clip({view.x - 40, view.y - 14, view.w + 80, view.h + 14});
    std::string clicked;
    for (size_t i = 0; i < games_.size(); i++) {
        const auto &g = games_[i];
        Rect r{view.x + float(i % kCols) * (cw + kGap), view.y + 4 + float(i / kCols) * row - sc, cw, cw};
        auto it = ui_.item(hash_id("g" + g.id), {r.x, r.y, r.w, r.h + 56}, true);
        if (r.y > view.b() + 40 || r.b() + 60 < view.y - 40) continue;
        Rect c = r.grow(7 * it.t - 6 * it.press);
        if (it.t < .99f) g_.shadow({c.x, c.y + 8, c.w, c.h}, 24, 22, .35f);
        cover(g, c, 24);
        focus_frame(c, 24, it.t);
        if (profile_ && profile_->stats(g.id).favorite) { g_.circle(c.r() - 34, c.y + 34, 21, {0, 0, 0, .62f}); g_.icon(icon::star_, c.r() - 34, c.y + 34, 25, kWarn); }
        if (info(g.platform).support == Support::Recognised) { g_.circle(c.x + 34, c.y + 34, 21, {0, 0, 0, .62f}); g_.icon(icon::lock_, c.x + 34, c.y + 34, 24, kDim); }
        g_.text_in(S, 25, {r.x + 4, r.b() + 12, r.w - 8, 38}, g.title, kDim.mix(kText, it.t));
        if (it.clicked) clicked = g.id;
    }
    g_.pop_clip();
    if (content > view.h) { float k = view.h / content; g_.fill({view.r() + 26, view.y + sc * k, 5, std::max(40.f, view.h * k)}, 2.5f, light(.45f)); }
    if (focus >= 0 && ui_.pressed(kX) && profile_) { auto &s = profile_->stats(games_[size_t(focus)].id); s.favorite = !s.favorite; profile_->save(); snd(1); if (vendor_ == 1) requery(); }
    if (focus >= 0 && ui_.pressed(kMinus)) game_menu(games_[size_t(focus)]);
    g_.text(M, 24, kLeftX, 1044, std::to_string(games_.size()) + (de_ ? games_.size() == 1 ? " Spiel" : " Spiele" : games_.size() == 1 ? " game" : " games"), kFaint);
    hint_bar({{"ZL/ZR", L("System", "System")}, {"–", L("Optionen", "Options")}, {"Y", L("Suche", "Search")}, {"X", L("Favorit", "Favourite")}, {"B", L("Zurück", "Back")}, {"A", "Details"}});
    if (!clicked.empty()) { snd(1); open_details(clicked); }
}

// ---- details -----------------------------------------------------------

void App::draw_details() {
    auto g = lib_.find(game_id_);
    if (!g) { go(back_ == Screen::Details ? Screen::Home : back_); return; }
    // background artwork on the right, fading into the page
    float par = std::sin(float(std::fmod(now_, 62.83)) * .1f) * 10;
    auto key = hero_key(*g);
    const Art *bg = key.empty() ? nullptr : &tex_.get(key);
    if (bg && bg->ready) g_.image_fade(bg->tex, {700 + par, -20, 1240, 860}, 0, 0, .95f * bg->fade * enter_, .3f);
    else if (auto ck = cover_key(*g); !ck.empty()) {
        auto &a = tex_.get(ck);
        if (a.ready) {
            g_.image_fade(a.blur, {560, -30, 1400, 880}, 0, 0, .80f * a.fade * enter_, .4f);
            float s = 490, w = s, h = s, ar = float(a.tex.w) / float(a.tex.h); if (ar > 1) h = w / ar; else w = h * ar;
            Rect c{1290 + (s - w) / 2 + par * .5f, 104 + (s - h) / 2, w, h};
            g_.glow(c, 30, 110, accent(.32f)); g_.shadow(c, 30, 60, .7f); g_.image(a.tex, c, 30, a.fade); g_.border(c, 30, 2, {1, 1, 1, .2f}, light(.35f));
        }
    }
    g_.fill({0, 540, kW, 320}, 0, {.012f, .008f, .035f, 0}, {.012f, .008f, .035f, 1});
    g_.fill({0, 860, kW, 220}, 0, {.012f, .008f, .035f, 1});

    Rect c{kLeftX, 150, 270, 380};
    if (g->native()) c = {kLeftX, 170, 290, 290};
    else if (auto ck = cover_key(*g); !ck.empty()) { auto &a = tex_.get(ck); if (a.ready) { float ar = float(a.tex.w) / float(a.tex.h); if (ar > .78f) c = {kLeftX, 170, 290, std::min(400.f, 290 / ar)}; } }
    g_.shadow({c.x, c.y + 10, c.w, c.h}, 24, 36, .6f);
    cover(*g, c, 24);
    float x = kLeftX + 340, y = 218;
    for (auto &l : g_.wrap(B, 58, g->title, 760, 3)) { g_.text(B, 58, x, y, l, kText); y += 70; }
    y -= 14;
    g_.fill({x, y - 27, 40, 40}, 11, accent().mix({0, 0, 0, 1}, .2f)); g_.icon(g->native() ? icon::gamepad_2_ : icon::joystick_, x + 20, y - 7, 27, kText);
    std::string meta = info(g->platform).name;
    if (!g->genre.empty()) meta += "  •  " + g->genre;
    if (g->year) meta += "  •  " + std::to_string(g->year);
    g_.text_in(M, 28, {x + 56, y - 30, 720, 46}, meta, kDim.mix(kText, .5f));
    y += 56;
    std::string desc = g->description;
    if (desc.empty()) {
        auto &pi = info(g->platform);
        if (g->native()) desc = (g->publisher.empty() ? "" : std::string(L("Von ", "By ")) + g->publisher + ". ") + (g->version.empty() ? "" : std::string("Version ") + g->version + ". ") + (g->dlc_count ? std::to_string(g->dlc_count) + (g->dlc_count == 1 ? L(" Zusatzinhalt installiert.", " add-on installed.") : L(" Zusatzinhalte installiert.", " add-ons installed.")) : "");
        else if (pi.support == Support::Recognised) desc = L("Dieses System wird erkannt, ein Emulator ist in dieser Version noch nicht enthalten.", "This system is recognised, but this release does not include an emulator for it yet.");
        else if (pi.support == Support::Experimental && g->developer.empty()) desc = L("Experimentell: ", "Experimental: ") + std::string(emulator(pi) ? emulator(pi)->title : pi.core) + L(" läuft auf der Switch V1 nicht mit jedem Spiel in voller Geschwindigkeit.", " does not run every game at full speed on a Switch V1.");
        else desc = (g->developer.empty() ? "" : std::string(L("Entwickelt von ", "Developed by ")) + g->developer + ". ") + (g->players > 1 ? de_ ? "Für bis zu " + std::to_string(g->players) + " Spieler. " : "Up to " + std::to_string(g->players) + " players. " : "") + (settings_.auto_save_state ? L("Der letzte Stand wird automatisch geladen.", "The last state loads automatically.") : "");
    }
    for (auto &l : g_.wrap(M, 27, desc, 740, 3)) { g_.text(M, 27, x, y, l, kDim); y += 40; }

    PlayStats none;
    auto &s = profile_ ? profile_->stats(g->id) : none;
    bool running = this->running(*g);
    ui_.default_focus(hash_id("d-play"));
    if (button("d-play", {kLeftX, 640, 560, 106}, running ? L("Fortsetzen", "Resume") : L("Spielen", "Play"), icon::play_, true)) { play(g->id); return; }
    if (button("d-opt", {kLeftX + 592, 640, 480, 106}, L("Spieloptionen", "Game options"), icon::settings_)) {
        if (g->native()) game_menu(*g);
        else if (emulator(info(g->platform))) message(L("Spieloptionen", "Game options"), std::string(emulator(info(g->platform))->title) + L(" hat ein eigenes Menü mit allen Einstellungen. Es öffnet sich im laufenden Spiel. Spielstände liegen im Ordner dieses Emulators und gelten für alle Profile.", " has its own menu with all settings. It opens inside the running game. Saves stay in this emulator's folder and are shared by all profiles."));
        else { sheet_ = true; sheet_title_ = L("Spieloptionen", "Game options"); sheet_rows_ = [this] { return emulation_rows(); }; ui_.clear_focus(20); }
    }
    if (icon_button("d-fav", {kLeftX + 1104, 640, 116, 106}, icon::star_, s.favorite)) { s.favorite = !s.favorite; profile_->save(); toast(s.favorite ? L("Zu Favoriten hinzugefügt", "Added to favourites") : L("Aus Favoriten entfernt", "Removed from favourites"), icon::star_); }
    if (s.favorite) g_.icon(icon::star_, kLeftX + 1162, 693, 36, kWarn);
    if (icon_button("d-more", {kLeftX + 1240, 640, 116, 106}, icon::ellipsis_)) game_menu(*g);
    float sx = kLeftX + 60;
    auto stat = [&](uint32_t ic, const char *l, const std::string &v) {
        g_.circle(sx, 872, 48, {.090f, .058f, .165f, 1}); g_.border({sx - 48, 824, 96, 96}, 48, 1.8f, light(.45f), accent(.2f)); g_.icon(ic, sx, 872, 44, light());
        g_.text(M, 25, sx + 76, 862, l, kDim); g_.text(B, 33, sx + 76, 902, v, kText);
        sx += 560;
    };
    stat(icon::clock_, L("Spielzeit", "Play time"), play_time(s.seconds));
    stat(icon::rocket_, L("Gestartet", "Launched"), std::to_string(s.launches) + (s.launches == 1 ? L(" Mal", " time") : L(" Mal", " times")));
    stat(icon::history_, L("Zuletzt gespielt", "Last played"), when(s.last_played));
    if (ui_.pressed(kB)) { snd(2); go(back_); return; }
    if (ui_.pressed(kPlus)) open_cc_ = true;
    logo(kLeftX + 100, 62, 208, .9f);
    hint_bar({{"+", L("Schnellmenü", "Quick menu")}, {"B", L("Zurück", "Back")}, {"A", L("Auswählen", "Select")}});
}

// ---- store -------------------------------------------------------------

void App::draw_store_install(Rect r) {
    bool on = web_ && web_->running();
    g_.fill({r.x + 48, r.y + 44, 86, 86}, 24, {.14f, .10f, .24f, 1}, {.07f, .045f, .13f, 1}); g_.border({r.x + 48, r.y + 44, 86, 86}, 24, 2, light(.4f)); g_.icon(icon::package_, r.x + 91, r.y + 87, 50, kText);
    g_.text(B, 42, r.x + 166, r.y + 78, L("Netzwerk-Installer", "Network installer"), kText);
    float y = r.y + 126;
    for (auto &l : g_.wrap(M, 26, L("Lade ROMs und Disc-Abbilder bequem über deinen PC im Browser auf deine Konsole. NSP- und XCI-Dateien werden erkannt, aber noch nicht installiert.", "Send ROMs and disc images from your PC to the console with a browser. NSP and XCI files are recognised but not installed yet."), r.w - 240, 3)) { g_.text(M, 26, r.x + 166, y, l, kDim); y += 38; }
    Rect b{r.x + 48, r.y + 218, r.w - 96, 456};
    auto it = ui_.item(hash_id("srv"), b);
    g_.fill(b, 28, accent().mix({.02f, .01f, .05f, 1}, .70f), accent().mix({.02f, .01f, .05f, 1}, .50f));
    g_.inner_glow(b, 28, 90, accent(.35f));
    g_.border(b, 28, 2.4f, light(.95f), accent(.9f));
    g_.glow(b, 28, 26, accent(.28f + .3f * it.t));
    if (it.t > .01f) g_.border(b.grow(6), 34, 3, light(it.t));
    g_.icon(icon::monitor_, b.cx(), b.y + 78, 100, light());
    g_.text(B, 36, b.cx(), b.y + 178, on ? L("Mit dem PC verbinden", "Connect with your PC") : L("Server starten", "Start server"), kText, Align::Center);
    g_.line(b.x + 34, b.r() - 34, b.y + 212, light(.45f));
    if (on) {
        auto url = "http://" + st_.ip + ":" + std::to_string(web_->port());
        g_.text(M, 26, b.x + 50, b.y + 270, L("Öffne im Browser die Adresse:", "Open this address in the browser:"), kDim);
        for (int i = 0; i < 6; i++) { float a = float(i) * 1.0472f; g_.text(B, 46, b.x + 50 + std::cos(a) * 3, b.y + 334 + std::sin(a) * 3, url, accent(.22f)); }
        g_.text(B, 46, b.x + 50, b.y + 334, url, kText);
        float pw = g_.text(M, 36, b.x + 50, b.y + 402, "PIN: ", kText);
        g_.text(B, 40, b.x + 50 + pw + 6, b.y + 403, web_->pin(), kText);
        static std::string cached; static uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX]; static bool ok = false;
        if (cached != url) { cached = url; ok = qrcodegen_encodeText(url.c_str(), tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 6, qrcodegen_Mask_AUTO, true); }
        if (ok) {
            int n = qrcodegen_getSize(qr);
            Rect q{b.r() - 258, b.y + 236, 200, 200};
            g_.fill(q, 14, {1, 1, 1, 1});
            float k = 168.f / float(n), ox = q.x + 16, oy = q.y + 16;
            for (int yy = 0; yy < n; yy++) for (int xx = 0; xx < n;) {
                if (!qrcodegen_getModule(qr, xx, yy)) { xx++; continue; }
                int e = xx; while (e < n && qrcodegen_getModule(qr, e, yy)) e++;
                g_.fill({ox + float(xx) * k, oy + float(yy) * k, float(e - xx) * k, k + .4f}, 0, {.04f, .02f, .09f, 1});
                xx = e;
            }
        }
    } else {
        float ty = b.y + 278;
        for (auto &l : g_.wrap(M, 28, L("Der Server läuft nur, wenn du ihn hier startest, und nur in deinem Heimnetz. Danach erscheinen Adresse, PIN und QR-Code.", "The server only runs when you start it here, and only in your home network. Address, PIN and QR code appear afterwards."), b.w - 160, 3)) { g_.text(M, 28, b.cx(), ty, l, kDim.mix(kText, .3f), Align::Center); ty += 42; }
        float w = 60; key_glyph("A", b.cx() - w, b.y + 412, 22); g_.text(S, 29, b.cx() - w + 38, b.y + 422, L("Starten", "Start"), kText);
    }
    float sy = r.y + 716;
    g_.circle(r.x + 62, sy, 10, on ? kGood : kFaint); if (on) g_.glow({r.x + 52, sy - 10, 20, 20}, 10, 16, kGood.alpha(.5f));
    std::string state = on ? L("Server aktiv (LAN/WLAN)", "Server active (LAN/Wi-Fi)") : L("Server ist aus", "Server is off");
    if (on && web_->client_connected()) state += L("  •  Browser verbunden", "  •  Browser connected");
    g_.text(M, 25, r.x + 86, sy + 9, state, kDim);
    g_.text(M, 25, r.r() - 48, sy + 9, format_size(storage_.sd_free) + L(" frei", " free"), kDim, Align::Right);
    if (it.clicked) {
        if (!on) server(true);
        else if (web_->busy()) ask({L("Server beenden?", "Stop the server?"), L("Eine Übertragung läuft noch. Die Datei muss danach neu übertragen werden.", "A transfer is still running. The file has to be sent again afterwards."), {{L("Beenden", "Stop"), [this] { server(false); }, icon::x_, true}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::globe_});
        else server(false);
    }
}

void App::draw_store() {
    top_bar(3);
    Rect side{kLeftX, 150, 440, 850}, main{kLeftX + 472, 150, 1256, 850};
    panel(side, 30);
    g_.inner_glow(side, 30, 60, accent(.16f));
    for (int i = 0; i < 6; i++) { float a = float(i) * 1.0472f; g_.text(B, 42, side.cx() + std::cos(a) * 3, side.y + 88 + std::sin(a) * 3, "VERTEX Store", accent(.20f), Align::Center); }
    g_.text(B, 42, side.cx(), side.y + 88, "VERTEX Store", light().mix({1, 1, 1, 1}, .55f), Align::Center);
    struct P { const char *de, *en; uint32_t ic; };
    static const P pages[] = {{"Spiele installieren", "Install games", icon::package_}, {"Downloads", "Downloads", icon::download_}, {"Updates", "Updates", icon::refresh_cw_}, {"Homebrew", "Homebrew", icon::code_}, {"Add-ons / DLC", "Add-ons / DLC", icon::puzzle_}, {"Verwalten", "Manage", icon::folder_}};
    for (int i = 0; i < 6; i++) if (side_item("s" + std::to_string(i), {side.x + 24, side.y + 138 + float(i) * 94, side.w - 48, 76}, L(pages[i].de, pages[i].en), pages[i].ic, int(store_page_) == i)) { store_page_ = StorePage(i); storage_ = sys_.storage(); }
    ui_.default_focus(store_page_ == StorePage::Install ? hash_id("srv") : hash_id("s" + std::to_string(int(store_page_))));
    panel(main, 30, .75f);
    Rect list{main.x + 40, main.y + 116, main.w - 80, main.h - 150};
    auto title = [&](const char *t, const std::string &right = "") { g_.text(B, 38, main.x + 48, main.y + 78, t, kText); g_.text(M, 25, main.r() - 48, main.y + 76, right, kDim, Align::Right); };
    std::vector<Row> v;
    switch (store_page_) {
    case StorePage::Install: draw_store_install(main); break;
    case StorePage::Downloads: {
        title(L("Übertragungen", "Transfers"));
        if (web_) for (auto &u : web_->uploads()) {
            Row r; r.label = u.name; r.group = 0;
            int pc = u.size ? int(u.received * 100 / u.size) : 0;
            r.value = std::to_string(pc) + " %";
            r.note = format_size(u.received) + " / " + format_size(u.size) + (u.active ? "  •  " + format_size(uint64_t(u.bytes_per_second)) + "/s" : L("  •  Pausiert", "  •  Paused"));
            v.push_back(r);
        }
        for (auto &i : import_log_) { Row r; r.group = 1; r.label = import_text(i); auto g = lib_.find(i.game_id); r.value = g ? info(g->platform).short_name : ""; if (g) { auto id = g->id; r.kind = Row::Action; r.act = [this, id] { open_details(id); }; } v.push_back(r); }
        if (v.empty()) empty_state(list, icon::download_, L("Keine Übertragungen", "No transfers"), L("Hier siehst du Uploads aus dem Browser und was daraus geworden ist.", "Uploads from the browser and their results appear here."));
        break;
    }
    case StorePage::Updates: {
        draw_update(main);
        break;
    }
    case StorePage::Homebrew:
        title("Homebrew", "/switch");
        for (auto &h : homebrew_) v.push_back({Row::Action, h.name, h.version, h.author, [this, h] { run_homebrew(h); }});
        if (v.empty()) empty_state(list, icon::code_, L("Kein Homebrew gefunden", "No homebrew found"), L("NRO-Dateien im Ordner /switch der SD-Karte erscheinen hier.", "NRO files in the /switch folder of the SD card appear here."));
        break;
    case StorePage::AddOns:
        title("Add-ons / DLC");
        for (auto &g : lib_.all()) if (g.native() && g.dlc_count) { auto id = g.id; v.push_back({Row::Action, g.title, std::to_string(g.dlc_count) + " DLC", "", [this, id] { open_details(id); }}); }
        if (v.empty()) empty_state(list, icon::puzzle_, L("Keine Zusatzinhalte installiert", "No add-ons installed"), L("VERTEX zeigt hier DLC, die Horizon zu deinen Spielen kennt.", "VERTEX lists the DLC Horizon knows for your games."));
        break;
    default: {
        title(L("Verwalten", "Manage"), format_size(storage_.sd_free) + L(" frei auf der SD-Karte", " free on the SD card"));
        auto all = lib_.all();
        std::sort(all.begin(), all.end(), [](auto &a, auto &b) { return a.size > b.size; });
        for (auto &g : all) { auto id = g.id; v.push_back({Row::Action, g.title, g.native() && g.has_update ? L("Update nötig", "Update required") : g.size ? format_size(g.size) : "", info(g.platform).name + (g.native() && !g.version.empty() ? "  •  v" + g.version : std::string()), [this, id] { if (auto c = lib_.find(id)) game_menu(*c); }}); }
        if (v.empty()) empty_state(list, icon::folder_, L("Nichts zu verwalten", "Nothing to manage"), L("Installierte Spiele erscheinen hier mit ihrer Größe.", "Installed games appear here with their size."));
    }
    }
    if (!v.empty()) rows("st" + std::to_string(int(store_page_)), list, v);
    if (ui_.pressed(kB)) { snd(2); go(Screen::Home); return; }
    hint_bar({{"L/R", L("Bereich", "Section")}, {"B", L("Zurück", "Back")}, {"A", L("Auswählen", "Select")}});
}

void App::draw_update(Rect r) {
    Release rel; std::string err;
    { std::lock_guard l(box_m_); rel = release_; err = upd_error_; }
    auto s = upd_.load();
    g_.text(B, 38, r.x + 48, r.y + 78, L("Softwareupdate", "Software update"), kText);
    g_.text(M, 25, r.r() - 48, r.y + 76, std::string(L("Installiert: ", "Installed: ")) + VERTEX_VERSION, kDim, Align::Right);
    bool have = s == Upd::Available || s >= Upd::Received;
    if (!have) {
        const char *t = s == Upd::Checking ? L("Suche nach Updates …", "Checking for updates …") : s == Upd::Current ? L("VERTEX ist auf dem neuesten Stand", "VERTEX is up to date") : s == Upd::Unreachable ? L("Keine Version abrufbar", "No version available") : L("Nach Updates suchen", "Check for updates");
        const char *d = s == Upd::Unreachable ? L("Auf GitHub ist keine öffentliche Version zu finden. Du kannst ein Update-Paket auch vom PC schicken: Starte unter „Spiele installieren“ den Server und lade das ZIP im Browser hoch.", "There is no public version on GitHub. You can also send an update package from your PC: start the server under \"Install games\" and upload the ZIP in the browser.")
                                              : L("VERTEX sucht auf GitHub nach neuen Versionen. Ein Update-Paket kannst du auch vom PC über die Installer-Seite schicken.", "VERTEX looks for new versions on GitHub. You can also send an update package from your PC through the installer page.");
        g_.icon(s == Upd::Current ? icon::check_ : icon::refresh_cw_, r.cx(), r.y + 290, 96, s == Upd::Current ? kGood : light());
        g_.text(B, 36, r.cx(), r.y + 400, t, kText, Align::Center);
        float y = r.y + 454;
        for (auto &l : g_.wrap(M, 26, d, 900, 4)) { g_.text(M, 26, r.cx(), y, l, kDim, Align::Center); y += 38; }
        if (s != Upd::Checking && button("up-go", {r.cx() - 190, r.y + 640, 380, 92}, L("Jetzt suchen", "Check now"), icon::refresh_cw_, true)) check_update();
        return;
    }
    // what it is
    Rect b{r.x + 48, r.y + 116, r.w - 96, 150};
    g_.fill(b, 26, {.105f, .075f, .185f, .9f}, {.06f, .042f, .115f, .9f}); g_.border(b, 26, 1.8f, light(.45f), accent(.25f));
    g_.fill({b.x + 26, b.y + 23, 104, 104}, 24, accent().mix({0, 0, 0, 1}, .35f), accent().mix({0, 0, 0, 1}, .7f)); g_.icon(icon::download_, b.x + 78, b.cy(), 56, kText);
    g_.text(B, 36, b.x + 160, b.y + 66, "VERTEX " + rel.info.version, kText);
    g_.text(M, 25, b.x + 160, b.y + 108, std::string("DMC Systems  •  ") + (rel.info.size ? format_size(rel.info.size) + "  •  " : "") + (rel.url.empty() ? L("vom PC empfangen", "received from your PC") : L("auf GitHub verfügbar", "available on GitHub")), kDim);
    // what is new
    g_.text(B, 28, r.x + 52, r.y + 322, L("Was ist neu?", "What's new"), light());
    auto &notes = de_ ? rel.info.notes_de : rel.info.notes_en;
    float y = r.y + 372, end = r.y + 636;
    bool cut = false;
    for (size_t p = 0; p < notes.size() && !cut;) {
        auto e = std::min(notes.find('\n', p), notes.size());
        auto ls = g_.wrap(M, 26, notes.substr(p, e - p), r.w - 150, 3);
        if (y + float(ls.size()) * 36 > end) { cut = true; break; }
        g_.circle(r.x + 62, y - 9, 5, light());
        for (auto &l : ls) { g_.text(M, 26, r.x + 86, y, l, kText); y += 36; }
        y += 8;
        p = e + 1;
    }
    if (cut) g_.text(M, 24, r.x + 86, y, L("… und mehr", "… and more"), kDim);
    if (notes.empty()) g_.text(M, 26, r.x + 52, y, L("Für dieses Paket gibt es keine Beschreibung.", "This package has no description."), kDim);
    // action
    float by = r.y + 714;
    if (s == Upd::Downloading || s == Upd::Preparing || s == Upd::Ready) {
        float p = s == Upd::Ready ? 1.f : std::clamp(upd_progress_.load(), 0.f, 1.f);
        g_.text(S, 27, r.x + 52, by + 4, s == Upd::Downloading ? L("Wird geladen …", "Downloading …") : s == Upd::Preparing ? L("Wird geprüft und vorbereitet …", "Checking and preparing …") : L("Fertig. Die Konsole startet jetzt neu.", "Done. The console restarts now."), kText);
        float right = s == Upd::Downloading ? r.r() - 320 : r.r() - 52;
        g_.text(S, 27, right, by + 4, std::to_string(int(p * 100)) + " %", kDim, Align::Right);
        Rect bar{r.x + 52, by + 30, right - r.x - 52, 16}, full{bar.x, bar.y, std::max(16.f, bar.w * p), 16};
        g_.fill(bar, 8, {.12f, .09f, .2f, 1}); g_.fill(full, 8, light(), accent()); g_.glow(full, 8, 14, accent(.5f));
        if (s == Upd::Downloading && button("up-stop", {r.r() - 280, by - 26, 232, 84}, L("Abbrechen", "Cancel"), icon::x_)) upd_cancel_ = true;
        return;
    }
    bool bad = s == Upd::Failed;
    std::string t = bad ? update_error(err) : L("Spiele, Spielstände und Einstellungen bleiben erhalten. Horizon OS, Atmosphère und hekate werden nicht verändert.", "Games, saves and settings are kept. Horizon OS, Atmosphère and hekate are not changed.");
    float ty = by + 4;
    for (auto &l : g_.wrap(M, 24, t, r.w - 560, 3)) { g_.text(M, 24, r.x + 52, ty, l, bad ? kBad : kDim); ty += 33; }
    if (button("up-go", {r.r() - 448, by - 26, 400, 96}, bad ? L("Erneut versuchen", "Try again") : L("Jetzt installieren", "Install now"), icon::download_, true))
        ask({de_ ? "VERTEX " + rel.info.version + " installieren?" : "Install VERTEX " + rel.info.version + "?",
             L("Lass die Konsole eingeschaltet, am besten am Ladekabel. Sie startet danach von selbst neu.", "Keep the console switched on, ideally on the charger. It restarts by itself afterwards.") + std::string(suspended_ ? L(" Das pausierte Spiel wird dabei beendet, speichere vorher.", " The paused game will be closed, save it first.") : ""),
             {{L("Installieren", "Install"), [this] { install_update(); }, icon::download_, false}, {L("Später", "Later"), nullptr, 0, false}}, icon::download_});
}

// ---- apps --------------------------------------------------------------

// Screenshots and videos of Horizon together with the ones VERTEX and the
// emulators store in /vertex/screenshots.
void App::draw_album() {
    top_bar(2);
    bool open = capture_ >= 0;
    struct F { const char *de, *en; uint32_t ic; };
    static const F fs[] = {{"Alle", "All", icon::layout_grid_}, {"Bilder", "Pictures", icon::image_}, {"Videos", "Videos", icon::video_}};
    float x = kLeftX;
    auto filter = [this](int f) { album_filter_ = f; load_album(); };
    for (int i = 0; i < 3; i++) {
        float w = g_.measure(S, 25, L(fs[i].de, fs[i].en)) + 96;
        Rect r{x, 148, w, 64};
        auto id = "af" + std::to_string(i);
        auto it = ui_.item(hash_id(id), r);
        panel(r, 17, .8f);
        float s = ui_.anim(hash_id(id) + 7, album_filter_ == i ? 1.f : 0.f);
        if (s > .01f) { g_.fill(r, 17, accent().mix({0, 0, 0, 1}, .22f).alpha(s), accent().mix({0, 0, 0, 1}, .55f).alpha(s)); g_.border(r, 17, 2, light(.9f * s), accent(s)); }
        focus_frame(r, 17, it.t, it.press);
        g_.icon(fs[i].ic, x + 38, r.cy(), 28, kText); g_.text(S, 25, x + 64, r.cy() + 9, L(fs[i].de, fs[i].en), kText);
        if (it.clicked) { snd(1); filter(i); }
        x += w + 14;
    }
    if (ui_.pressed(kZL)) { snd(0); filter((album_filter_ + 2) % 3); }
    if (ui_.pressed(kZR)) { snd(0); filter((album_filter_ + 1) % 3); }
    if (ui_.pressed(kB)) { snd(2); go(Screen::Home); return; }
    Rect view{kLeftX, 240, 1728, 762};
    if (album_.empty()) {
        empty_state(view, album_filter_ == 2 ? icon::video_ : icon::image_, album_filter_ == 2 ? L("Noch keine Videos", "No videos yet") : L("Noch keine Aufnahmen", "No captures yet"),
                    L("Die Aufnahmetaste speichert im Spiel ein Bild. Gedrückt gehalten sichert sie in vielen Switch-Spielen die letzten 30 Sekunden als Video.", "The capture button saves a picture while you play. Held down, it keeps the last 30 seconds as a video in many Switch games."));
        hint_bar({{"L/R", L("Bereich", "Section")}, {"ZL/ZR", L("Ansicht", "View")}, {"B", L("Zurück", "Back")}});
        return;
    }
    constexpr int kCols = 4;
    constexpr float kGap = 28;
    float cw = (view.w - kGap * (kCols - 1)) / kCols, ch = cw * 9 / 16, row = ch + 100;
    int focus = -1;
    for (size_t i = 0; i < album_.size(); i++) if (ui_.is_focused(hash_id("p" + album_[i].id))) focus = int(i);
    ui_.default_focus(hash_id("p" + album_[0].id));
    float content = float((album_.size() + kCols - 1) / kCols) * row;
    int at = open ? capture_ : focus >= 0 ? focus : 0;
    float sc = ui_.scroll_to(hash_id("album" + std::to_string(album_filter_)), view, float(at / kCols) * row, row, content, 14);
    g_.push_clip({view.x - 40, view.y - 14, view.w + 80, view.h + 14});
    int clicked = -1;
    for (size_t i = 0; i < album_.size(); i++) {
        auto &c = album_[i];
        Rect r{view.x + float(i % kCols) * (cw + kGap), view.y + 4 + float(i / kCols) * row - sc, cw, ch};
        auto it = ui_.item(hash_id("p" + c.id), {r.x, r.y, r.w, r.h + 76}, true);
        if (it.clicked) clicked = int(i);
        if (r.y > view.b() + 40 || r.b() + 80 < view.y - 40) continue;
        Rect f = r.grow(6 * it.t - 6 * it.press);
        g_.fill(f, 20, kPanelTop, kPanelBottom);
        auto &art = tex_.get("thumb:" + c.id);
        if (art.ready) g_.image(art.tex, f, 20, art.fade);
        else g_.icon(art.failed ? icon::circle_alert_ : c.video ? icon::video_ : icon::image_, f.cx(), f.cy(), 54, kFaint);
        g_.border(f, 20, 1.6f, {1, 1, 1, .18f}, {1, 1, 1, .07f});
        if (c.video) { g_.circle(f.cx(), f.cy(), 38, {0, 0, 0, .62f}); g_.icon(icon::play_, f.cx() + 3, f.cy(), 38, kText); }
        focus_frame(f, 20, it.t);
        g_.text_in(S, 24, {r.x + 4, r.b() + 10, r.w - 8, 34}, c.title.empty() ? L("Andere Software", "Other software") : c.title, kDim.mix(kText, it.t));
        g_.text_in(M, 21, {r.x + 4, r.b() + 42, r.w - 8, 30}, capture_time(c), kFaint);
    }
    g_.pop_clip();
    if (content > view.h) { float k = view.h / content; g_.fill({view.r() + 26, view.y + sc * k, 5, std::max(40.f, view.h * k)}, 2.5f, light(.45f)); }
    g_.text(M, 24, kLeftX, 1044, std::to_string(album_.size()) + (de_ ? album_.size() == 1 ? " Aufnahme" : " Aufnahmen" : album_.size() == 1 ? " capture" : " captures"), kFaint);
    hint_bar({{"L/R", L("Bereich", "Section")}, {"ZL/ZR", L("Ansicht", "View")}, {"B", L("Zurück", "Back")}, {"A", L("Ansehen", "View")}});
    if (clicked >= 0) { snd(1); capture_ = clicked; ui_.snap(hash_id("capture"), 0); ui_.clear_focus(5); }
}

// One capture, full screen. Left and right page through the album.
void App::draw_capture() {
    if (capture_ >= int(album_.size())) { capture_ = -1; return; }
    ui_.set_layer(5);
    float t = ui_.anim(hash_id("capture"), 1, 14);
    auto c = album_[size_t(capture_)];
    auto page = [&](int d) { int n = capture_ + d; if (n >= 0 && n < int(album_.size())) { capture_ = n; snd(0); } };
    auto close = [&] { snd(2); ui_.set_layer(0); ui_.focus(hash_id("p" + c.id)); capture_ = -1; };
    auto remove = [this, c] {
        ask({c.video ? L("Video löschen?", "Delete video?") : L("Bild löschen?", "Delete picture?"), capture_time(c) + "\n" + L("Die Aufnahme wird endgültig gelöscht.", "The capture is deleted for good."),
             {{L("Löschen", "Delete"), [this, c] {
                   bool ok = c.path.empty() ? sys_.delete_capture(c.id) : remove_tree(c.path);
                   if (ok) load_album();
                   toast(ok ? L("Aufnahme gelöscht", "Capture deleted") : L("Löschen fehlgeschlagen", "Could not delete"), ok ? icon::trash_2_ : icon::circle_alert_);
               }, icon::trash_2_, true}, {L("Behalten", "Keep"), nullptr, 0, false}}, icon::trash_2_});
    };
    g_.set_opacity(t);
    g_.fill({0, 0, kW, kH}, 0, {.010f, .006f, .024f, 1});
    Rect v{120, 24, 1680, 945};
    auto &small = tex_.get("thumb:" + c.id);
    const Art *art = c.video ? &small : &tex_.get("capture:" + c.id);
    if (small.ready && (c.video || !(art->ready && art->fade >= 1))) g_.image_contain(small.tex, v, 1);
    if (!c.video && art->ready) g_.image_contain(art->tex, v, art->fade);
    if (art->failed && !small.ready) empty_state(v, icon::circle_alert_, L("Aufnahme nicht lesbar", "Capture not readable"), "");
    bool go_play = false;
    // Buttons first: the widgets below are for touch only.
    if (ui_.pressed(kLeft)) page(-1);
    if (ui_.pressed(kRight)) page(1);
    if (ui_.pressed(kA) && c.video) go_play = true;
    if (ui_.pressed(kX)) { remove(); }
    if (ui_.pressed(kB)) { close(); g_.set_opacity(1); return; }
    auto tap = [&](const char *id, Rect r, uint32_t ic) {
        auto it = ui_.item(hash_id(id), r);
        g_.circle(r.cx(), r.cy(), r.w / 2, {.08f, .05f, .15f, .75f}); g_.icon(ic, r.cx(), r.cy(), r.w * .5f, kText);
        return it.clicked;
    };
    if (c.video) go_play |= tap("cp-play", {v.cx() - 70, v.cy() - 70, 140, 140}, icon::play_);
    if (capture_ > 0 && tap("cp-prev", {28, 460, 72, 72}, icon::chevron_left_)) page(-1);
    if (capture_ + 1 < int(album_.size()) && tap("cp-next", {kW - 100, 460, 72, 72}, icon::chevron_right_)) page(1);
    if (tap("cp-del", {kW - 100, 130, 72, 72}, icon::trash_2_)) remove();
    if (tap("cp-close", {kW - 100, 36, 72, 72}, icon::x_)) { close(); g_.set_opacity(1); return; }
    std::string text = c.title.empty() ? L("Andere Software", "Other software") : c.title;
    g_.text_in(S, 26, {kLeftX, 984, 760, 40}, text, kText);
    g_.text_in(M, 22, {kLeftX, 1022, 760, 34}, capture_time(c) + "   " + format_size(c.size) + "   " + std::to_string(capture_ + 1) + " / " + std::to_string(album_.size()), kDim);
    if (c.video) hint_bar({{"X", L("Löschen", "Delete")}, {"B", L("Zurück", "Back")}, {"A", L("Im Systemalbum abspielen", "Play in the system album")}});
    else hint_bar({{"X", L("Löschen", "Delete")}, {"B", L("Zurück", "Back")}});
    g_.set_opacity(1);
    if (go_play) open_external(External::Album);
}

// ---- apps --------------------------------------------------------------

void App::draw_apps() {
    top_bar(4);
    Rect view{kLeftX, 150, 1728, 850};
    struct A { std::string id, name, sub, key; uint32_t ic; std::function<void()> act; };
    std::vector<A> v = {
        {"a-album", L("Systemalbum", "System album"), L("Videos abspielen", "Play videos"), "", icon::video_, [this] { open_external(External::Album); }},
        {"a-pad", "Controller", L("Verbinden", "Pair"), "", icon::gamepad_2_, [this] { sys_.pair_controllers(); }},
        {"a-mii", "Mii Editor", L("Miis bearbeiten", "Edit Miis"), "", icon::users_, [this] { open_external(External::MiiEdit); }},
        {"a-net", L("Internet", "Internet"), L("WLAN einrichten", "Set up Wi-Fi"), "", icon::wifi_, [this] { open_external(External::NetConnect); }}};
    for (auto &h : homebrew_) v.push_back({"n" + h.path, h.name, h.author.empty() ? "Homebrew" : h.author, "nro:" + h.path, icon::code_, [this, h] { run_homebrew(h); }});
    constexpr int kCols = 4;
    float gap = 28, cw = (view.w - gap * 3) / 4, ch = 176, row = ch + gap;
    int f = 0;
    for (size_t i = 0; i < v.size(); i++) if (ui_.is_focused(hash_id(v[i].id))) f = int(i);
    ui_.default_focus(hash_id(v[0].id));
    float content = float((v.size() + 3) / kCols) * row;
    float sc = ui_.scroll_to(hash_id("apps"), view, float(f / kCols) * row, row, content, 16);
    g_.push_clip({view.x - 40, view.y - 12, view.w + 80, view.h + 12});
    std::function<void()> act;
    for (size_t i = 0; i < v.size(); i++) {
        auto &a = v[i];
        Rect r{view.x + float(i % kCols) * (cw + gap), view.y + 4 + float(i / kCols) * row - sc, cw, ch};
        auto it = ui_.item(hash_id(a.id), r, true);
        if (r.y > view.b() + 20 || r.b() < view.y - 20) continue;
        panel(r, 24);
        g_.fill(r, 24, accent(.22f * it.t));
        focus_frame(r, 24, it.t, it.press);
        Rect ic{r.x + 26, r.y + 28, 120, 120};
        const Art *art = a.key.empty() ? nullptr : &tex_.get(a.key);
        if (art && art->ready) g_.image(art->tex, ic, 20, art->fade);
        else { g_.fill(ic, 20, accent().mix({0, 0, 0, 1}, .35f), accent().mix({0, 0, 0, 1}, .72f)); g_.border(ic, 20, 1.6f, light(.4f)); g_.icon(a.ic, ic.cx(), ic.cy(), 58, kText); }
        g_.text_in(S, 29, {r.x + 170, r.y + 44, cw - 190, 44}, a.name, kText);
        g_.text_in(M, 23, {r.x + 170, r.y + 90, cw - 190, 40}, a.sub, kDim);
        if (it.clicked) act = a.act;
    }
    g_.pop_clip();
    if (act) { snd(1); act(); }
    if (ui_.pressed(kB)) { snd(2); go(Screen::Home); return; }
    hint_bar({{"L/R", L("Bereich", "Section")}, {"B", L("Zurück", "Back")}, {"A", L("Öffnen", "Open")}});
}

// ---- settings ----------------------------------------------------------

std::vector<Row> App::emulation_rows() {
    auto t = [this](const char *l, const char *n, bool Settings::*m) { Row r; r.kind = Row::Toggle; r.label = l; r.note = n; r.on = settings_.*m; r.act = [this, m] { settings_.*m = !(settings_.*m); save_settings(); }; return r; };
    std::vector<Row> v = {
        t(L("Stand automatisch sichern und laden", "Save and load state automatically"), L("Beim Beenden sichern, beim nächsten Start dort weiterspielen", "Saves on exit and continues there on the next start"), &Settings::auto_save_state),
        t(L("Zurückspulen", "Rewind"), L("Braucht mehr Leistung", "Needs more performance"), &Settings::rewind)};
    Row a; a.kind = Row::Action; a.group = 1; a.label = L("Bildformat", "Aspect ratio"); a.value = settings_.aspect ? L("Ganzer Bildschirm", "Full screen") : "Original"; a.act = [this] { settings_.aspect = !settings_.aspect; save_settings(); };
    v.push_back(a);
    for (auto r : {t(L("Ganzzahlige Skalierung", "Integer scaling"), L("Gleichmäßig scharfe Pixel mit Rand", "Even, sharp pixels with borders"), &Settings::integer_scale), t(L("CRT-Filter", "CRT filter"), L("Bildzeilen wie auf einem Röhrenfernseher", "Scanlines like a tube television"), &Settings::crt_filter), t(L("Bildrate anzeigen", "Show frame rate"), "", &Settings::show_fps)}) { r.group = 1; v.push_back(r); }
    return v;
}

std::vector<Row> App::settings_rows(SettingsPage p) {
    std::vector<Row> v;
    auto inf = [&](std::string l, std::string val, int g = 0, std::string n = "") { v.push_back({Row::Info, std::move(l), std::move(val), std::move(n), nullptr, 0, nullptr, false, g}); };
    auto act = [&](std::string l, std::string val, int g, std::function<void()> f, std::string n = "") { v.push_back({Row::Action, std::move(l), std::move(val), std::move(n), std::move(f), 0, nullptr, false, g}); };
    auto tog = [&](std::string l, bool on, int g, std::function<void()> f, std::string n = "") { v.push_back({Row::Toggle, std::move(l), "", std::move(n), std::move(f), 0, nullptr, on, g}); };
    auto sli = [&](std::string l, float x, int g, std::function<void(float)> f) { v.push_back({Row::Slider, std::move(l), "", "", nullptr, x, std::move(f), false, g}); };
    switch (p) {
    case SettingsPage::General: {
        inf(L("Systeminformationen", "System information"), "VERTEX " VERTEX_VERSION);
        inf("Horizon OS", info_.firmware);
        inf("Atmosphère", info_.atmosphere + (info_.emummc ? "  •  emuMMC" : "  •  sysMMC"));
        act(L("Update überprüfen", "Check for update"), upd_ == Upd::Available || upd_ == Upd::Received ? L("Verfügbar", "Available") : "", 0, [this] { store_page_ = StorePage::Updates; go(Screen::Store); check_update(); });
        tog(L("Automatisch nach Updates suchen", "Check for updates automatically"), settings_.auto_update_check, 0, [this] { settings_.auto_update_check = !settings_.auto_update_check; save_settings(); }, L("Einmal am Tag auf GitHub. Installiert wird nur, wenn du es startest.", "Once a day on GitHub. Nothing is installed unless you start it."));
        act(L("Sprache", "Language"), settings_.language == "auto" ? L("Wie Konsole", "Same as console") : settings_.language == "de" ? "Deutsch" : "English", 1, [this] {
            auto o = [this](const char *k, const char *l) { return Option{l, [this, k] { settings_.language = k; save_settings(); }, settings_.language == k ? icon::check_ : 0u, false}; };
            ask({L("Sprache", "Language"), "", {o("auto", L("Wie Konsole", "Same as console")), o("de", "Deutsch"), o("en", "English")}, icon::languages_});
        });
        inf("Region", info_.region, 1);
        char d[32]; snprintf(d, sizeof d, "%02d.%02d.%04d  %02d:%02d", st_.day, st_.month, st_.year, st_.hour, st_.minute);
        inf(L("Zeit & Datum", "Time & date"), d, 1, info_.timezone);
        act(L("Energie", "Power"), L("Standby, Neustart, Ausschalten", "Sleep, restart, shut down"), 1, [this] { power_menu(); });
        break;
    }
    case SettingsPage::Users:
        for (auto &u : users_) act(u.name, u.id == user_ ? L("Aktiv", "Active") : "", 0, [this, u] { select_user(u.id); toast(u.name, icon::user_); });
        act(L("Benutzerseite öffnen", "Open user page"), "", 1, [this] { open_external(External::UserPage); });
        act(L("Neuer Benutzer", "New user"), "", 1, [this] { open_external(External::AddUser); });
        act(L("Profil wechseln", "Switch profile"), "", 1, [this] { go(Screen::Profiles); });
        break;
    case SettingsPage::Personal: {
        struct C { uint32_t c; const char *de, *en; };
        static const C cs[] = {{0x9B3DFF, "VERTEX Violett", "VERTEX violet"}, {0x4D7CFF, "Blau", "Blue"}, {0x14B8C4, "Türkis", "Teal"}, {0xE0389A, "Magenta", "Magenta"}, {0xE2572B, "Orange", "Orange"}};
        for (auto &c : cs) { act(L(c.de, c.en), "", 0, [this, c] { settings_.accent = c.c; save_settings(); }); v.back().swatch = c.c; v.back().on = settings_.accent == c.c; }
        tog(L("Startanimation", "Boot animation"), settings_.boot_animation, 1, [this] { settings_.boot_animation = !settings_.boot_animation; save_settings(); });
        tog(L("Menütöne", "Menu sounds"), settings_.sounds, 1, [this] { settings_.sounds = !settings_.sounds; save_settings(); });
        break;
    }
    case SettingsPage::Network:
        inf("Status", !st_.wireless_enabled ? L("Flugmodus", "Flight mode") : st_.online ? st_.wired ? "LAN" : L("WLAN verbunden", "Wi-Fi connected") : L("Nicht verbunden", "Not connected"));
        inf(L("IP-Adresse", "IP address"), st_.ip.empty() ? "–" : st_.ip);
        act(L("Internet einrichten", "Set up internet"), "", 1, [this] { open_external(External::NetConnect); });
        tog(L("Flugmodus", "Flight mode"), !st_.wireless_enabled, 1, [this] { bool on = st_.wireless_enabled; ask({on ? L("Flugmodus einschalten?", "Turn on flight mode?") : L("Flugmodus ausschalten?", "Turn off flight mode?"), on ? L("WLAN und kabellose Controller werden getrennt. Angesteckte Joy-Con funktionieren weiter.", "Wi-Fi and wireless controllers disconnect. Attached Joy-Con keep working.") : "", {{on ? L("Einschalten", "Turn on") : L("Ausschalten", "Turn off"), [this, on] { sys_.set_wireless(!on); next_status_ = 0; }, icon::plane_, false}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::plane_}); });
        tog(L("Cover online laden", "Download covers"), settings_.online_metadata, 2, [this] { settings_.online_metadata = !settings_.online_metadata; save_settings(); queue_covers(); }, L("Spielname wird an den libretro-Bilderserver bei GitHub gesendet", "Sends the game name to the libretro image server on GitHub"));
        break;
    case SettingsPage::Controllers:
        for (auto &c : pads_) inf(c.name, c.battery < 0 ? "" : std::to_string(c.battery) + " %" + (c.charging ? L("  lädt", "  charging") : ""));
        act(L("Controller verbinden", "Pair controllers"), "", 1, [this] { sys_.pair_controllers(); });
        act(L("Tastenbelegung ändern", "Change button mapping"), "", 1, [this] { open_external(External::ButtonMapping); });
        inf("Bluetooth", st_.bluetooth ? L("An", "On") : L("Aus", "Off"), 2);
        break;
    case SettingsPage::Display:
        sli(L("Helligkeit", "Brightness"), st_.brightness, 0, [this](float x) { st_.brightness = x; sys_.set_brightness(x); });
        tog(L("Automatische Helligkeit", "Automatic brightness"), st_.auto_brightness, 0, [this] { st_.auto_brightness = !st_.auto_brightness; sys_.set_auto_brightness(st_.auto_brightness); });
        inf(L("Ausgabe", "Output"), st_.docked ? L("Fernseher, 1080p", "TV, 1080p") : L("Handheld, 720p", "Handheld, 720p"), 1);
        break;
    case SettingsPage::Audio:
        sli(L("Lautstärke", "Volume"), st_.volume, 0, [this](float x) { st_.volume = x; sys_.set_volume(x); });
        tog(L("Hintergrundmusik", "Background music"), settings_.music, 1, [this] { settings_.music = !settings_.music; save_settings(); }, L("Läuft in den Menüs, nie in einem Spiel", "Plays in the menus, never in a game"));
        sli(L("Musiklautstärke", "Music volume"), settings_.music_volume, 1, [this](float x) { settings_.music_volume = x; save_at_ = now_ + .6; });
        tog(L("Menütöne", "Menu sounds"), settings_.sounds, 2, [this] { settings_.sounds = !settings_.sounds; save_settings(); });
        tog(L("Startsound", "Boot sound"), settings_.boot_sound, 2, [this] { settings_.boot_sound = !settings_.boot_sound; save_settings(); });
        break;
    case SettingsPage::Storage: {
        uint64_t retro = 0; int n = 0;
        for (auto &g : lib_.all()) if (!g.native()) { retro += g.size; n++; }
        inf(L("SD-Karte frei", "SD card free"), format_size(storage_.sd_free) + L(" von ", " of ") + format_size(storage_.sd_total));
        inf(L("Interner Speicher frei", "Internal storage free"), format_size(storage_.user_free) + L(" von ", " of ") + format_size(storage_.user_total), 0, info_.emummc ? "emuMMC" : "sysMMC");
        inf(L("Retro-Spiele", "Retro games"), format_size(retro), 1, std::to_string(n) + L(" Spiele unter /vertex/games", " games in /vertex/games"));
        act(L("Spiele verwalten", "Manage games"), "", 1, [this] { store_page_ = StorePage::Manage; go(Screen::Store); });
        break;
    }
    default:
        tog(L("Spiele vom internen Speicher anzeigen", "Show games on the internal storage"), settings_.show_internal_games, 9, [this] { settings_.show_internal_games = !settings_.show_internal_games; save_settings(); set_native(); refresh_stats(); requery(); }, L("Ausgeblendete Spiele und ihre Spielstände bleiben unverändert installiert", "Hidden games and their saves stay installed and unchanged"));
        for (auto &r : emulation_rows()) v.push_back(r);
        tog(L("Nintendo DS beschleunigen", "Speed up Nintendo DS"), settings_.nds_turbo, 1, [this] { settings_.nds_turbo = !settings_.nds_turbo; save_settings(); }, L("Experimentell. Ausschalten, wenn DS-Spiele abstürzen", "Experimental. Turn off if DS games crash"));
        for (auto &i : all_platforms()) {
            if (i.id == Platform::Unknown) continue;
            std::string bios;
            if (*i.bios) { std::string l = i.id == Platform::PS2 ? "ps2/*.bin" : i.bios; bios = !find_bios(paths_, i).empty() ? L("BIOS vorhanden", "BIOS present") : i.bios_required ? L("BIOS fehlt: ", "BIOS missing: ") + l : L("BIOS optional: ", "BIOS optional: ") + l; }
            inf(i.name, i.support == Support::Native ? L("Direkt auf Horizon", "Native on Horizon") : i.support == Support::CoreBuilt ? L("Emulator enthalten", "Emulator included") : i.support == Support::Experimental ? L("Experimentell", "Experimental") : L("Noch nicht unterstützt", "Not supported yet"), 2, bios);
        }
    }
    return v;
}

void App::draw_settings() {
    top_bar(5);
    Rect side{kLeftX, 150, 440, 850}, main{kLeftX + 496, 150, 1232, 850};
    g_.icon(icon::settings_, side.x + 46, side.y + 42, 44, kText);
    g_.text(B, 38, side.x + 84, side.y + 56, L("Einstellungen", "Settings"), kText);
    struct P { const char *de, *en; uint32_t ic; };
    static const P pages[] = {{"Allgemein", "General", icon::info_}, {"Benutzer", "Users", icon::user_}, {"Personalisierung", "Personalisation", icon::palette_}, {"Netzwerk", "Network", icon::wifi_}, {"Controller", "Controllers", icon::gamepad_2_}, {"Bildschirm", "Display", icon::monitor_}, {"Audio", "Audio", icon::volume_2_}, {"Speicher", "Storage", icon::hard_drive_}, {"Spiele & Emulatoren", "Games & emulators", icon::joystick_}};
    for (int i = 0; i < 9; i++) if (side_item("e" + std::to_string(i), {side.x, side.y + 96 + float(i) * 83, side.w, 68}, L(pages[i].de, pages[i].en), pages[i].ic, int(settings_page_) == i)) { settings_page_ = SettingsPage(i); pads_ = sys_.controllers(); }
    // Moving through the categories shows them right away.
    for (int i = 0; i < 9; i++) if (ui_.moved() && ui_.is_focused(hash_id("e" + std::to_string(i)))) settings_page_ = SettingsPage(i);
    ui_.default_focus(hash_id("e" + std::to_string(int(settings_page_))));
    g_.fill({side.r() + 28, side.y, 2, side.h}, 1, light(.10f), light(.25f));
    auto v = settings_rows(settings_page_);
    rows("se" + std::to_string(int(settings_page_)), main, v);
    if (ui_.pressed(kB)) { snd(2); go(Screen::Home); return; }
    hint_bar({{"L/R", L("Bereich", "Section")}, {"B", L("Zurück", "Back")}, {"A", L("Auswählen", "Select")}});
}

// ---- overlays ----------------------------------------------------------

void App::draw_control_center() {
    ui_.set_layer(10);
    float t = ui_.anim(hash_id("cc"), 1, 12);
    g_.fill({0, 0, kW, kH}, 0, {.01f, .005f, .03f, .52f * t});
    g_.set_opacity(t); g_.set_offset(0, (1 - t) * 40);
    Rect p{200, 130, 1520, 820}, left{p.x, p.y, 380, p.h};
    g_.shadow(p, 40, 70, .7f);
    g_.fill(p, 40, {.055f, .036f, .110f, .97f}, {.030f, .018f, .066f, .97f});
    g_.inner_glow(p, 40, 40, accent(.20f));
    g_.push_clip(left);
    g_.fill({left.x, left.y, left.w + 60, left.h}, 40, {.050f, .030f, .105f, 1}, accent().mix({0, 0, 0, 1}, .52f));
    g_.pop_clip();
    g_.fill({left.r(), left.y + 2, 2, left.h - 4}, 0, light(.12f), light(.40f));
    g_.border(p, 40, 2.4f, light(.55f), light(.95f)); g_.glow(p, 40, 34, accent(.32f));
    logo(left.cx(), left.y + 108, 270);
    g_.text(B, 84, left.cx(), left.y + 268, clock(), kText, Align::Center);
    static const char *wd[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"}, *we[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *md[] = {"Jan", "Feb", "März", "Apr", "Mai", "Juni", "Juli", "Aug", "Sept", "Okt", "Nov", "Dez"}, *me[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int m = std::clamp(st_.month - 1, 0, 11), wdi = std::clamp(st_.weekday, 0, 6);
    g_.text(S, 31, left.cx(), left.y + 322, de_ ? std::string(wd[wdi]) + ", " + std::to_string(st_.day) + ". " + md[m] : std::string(we[wdi]) + ", " + me[m] + " " + std::to_string(st_.day), kText, Align::Center);
    float ly = left.b() - 210;
    if (profile_) {
        std::string name = L("Gast", "Guest"); for (auto &u : users_) if (u.id == user_) name = u.name;
        avatar(user_, left.x + 82, ly, 38, 38); g_.text_in(S, 28, {left.x + 138, ly - 24, 220, 48}, name, kText); ly += 92;
    }
    g_.icon(st_.charging ? icon::battery_charging_ : icon::battery_full_, left.x + 82, ly, 42, kText); g_.text(S, 28, left.x + 138, ly + 10, std::to_string(st_.battery) + " %" + (st_.charging ? L("  lädt", "  charging") : ""), kText);

    auto tile = [&](const char *id, Rect r, uint32_t ic, const char *a, const std::string &b, bool on) {
        auto it = ui_.item(hash_id(id), r);
        if (on) { g_.fill(r, 26, accent().mix({0, 0, 0, 1}, .18f), accent().mix({0, 0, 0, 1}, .55f)); g_.inner_glow(r, 26, 40, light(.28f)); g_.border(r, 26, 2.4f, light(.95f), accent()); g_.glow(r, 26, 22, accent(.35f)); }
        else { g_.fill(r, 26, {.105f, .080f, .175f, 1}, {.066f, .048f, .120f, 1}); g_.border(r, 26, 1.6f, light(.24f), accent(.15f)); g_.fill(r, 26, accent(.26f * it.t)); }
        focus_frame(r, 26, it.t, it.press);
        g_.icon(ic, r.cx(), r.y + r.h * (b.empty() ? .40f : .32f), 58, kText);
        g_.text_in(S, 28, {r.x + 10, r.y + r.h * (b.empty() ? .66f : .56f), r.w - 20, 40}, a, kText, Align::Center);
        if (!b.empty()) g_.text_in(M, 25, {r.x + 10, r.y + r.h * .56f + 40, r.w - 20, 36}, b, on ? kText : kDim, Align::Center);
        if (it.clicked) snd(1);
        return it.clicked;
    };
    float x = left.r() + 50, y = p.y + 50, W = p.r() - x - 50, w3 = (W - 2 * 32) / 3;
    ui_.default_focus(hash_id("c-wifi"));
    if (tile("c-wifi", {x, y, w3, 214}, st_.online ? icon::wifi_ : icon::wifi_off_, st_.wired ? "LAN" : L("WLAN", "Wi-Fi"), !st_.wireless_enabled && !st_.wired ? L("Aus", "Off") : st_.online ? L("Verbunden", "Connected") : L("Nicht verbunden", "Not connected"), st_.online)) { cc_ = false; open_external(External::NetConnect); }
    if (tile("c-bt", {x + w3 + 32, y, w3, 214}, icon::bluetooth_, "Bluetooth", st_.bluetooth && st_.wireless_enabled ? L("An", "On") : L("Aus", "Off"), false)) { cc_ = false; settings_page_ = SettingsPage::Controllers; go(Screen::Settings); }
    if (tile("c-plane", {x + 2 * (w3 + 32), y, w3, 214}, icon::plane_, L("Flugmodus", "Flight mode"), st_.wireless_enabled ? L("Aus", "Off") : L("An", "On"), !st_.wireless_enabled)) {
        if (st_.wireless_enabled) ask({L("Flugmodus einschalten?", "Turn on flight mode?"), L("WLAN und kabellose Controller werden getrennt. Angesteckte Joy-Con funktionieren weiter.", "Wi-Fi and wireless controllers disconnect. Attached Joy-Con keep working."), {{L("Einschalten", "Turn on"), [this] { sys_.set_wireless(false); next_status_ = 0; }, icon::plane_, false}, {L("Abbrechen", "Cancel"), nullptr, 0, false}}, icon::plane_});
        else { sys_.set_wireless(true); next_status_ = 0; }
    }
    y += 246;
    // Horizon picks the clock profile itself; VERTEX shows it and does not overclock.
    std::string perf = st_.docked ? L("Docking-Modus", "Docked mode") : "Handheld";
    if (st_.temperature > 0) perf += "  " + std::to_string(int(st_.temperature + .5f)) + " °C";
    if (tile("c-perf", {x, y, 288, 214}, icon::rocket_, L("Leistung", "Performance"), perf, false)) { cc_ = false; settings_page_ = SettingsPage::General; go(Screen::Settings); }
    Rect sl{x + 320, y, W - 320, 214};
    g_.fill(sl, 26, {.075f, .056f, .130f, .8f}); g_.border(sl, 26, 1.4f, light(.12f));
    auto slider = [&](const char *id, float sx, float w, uint32_t ic, const char *l, float v, auto set) {
        Rect track{sx, sl.y + 128, w, 14}, hit{sx - 16, sl.y + 30, w + 32, 154};
        auto it = ui_.item(hash_id(id), hit);
        if (it.t > .01f) { g_.fill(hit, 18, accent(.14f * it.t)); g_.border(hit, 18, 2.4f, light(it.t)); }
        g_.icon(ic, sx + 15, sl.y + 72, 30, kText); g_.text(S, 27, sx + 42, sl.y + 82, l, kText);
        g_.text(M, 24, sx + w, sl.y + 82, std::to_string(int(v * 100 + .5f)) + " %", kDim, Align::Right);
        if (ui_.slide(hash_id(id), track, v)) set(v);
        g_.fill(track, 7, {.20f, .17f, .29f, 1}); g_.fill_h({track.x, track.y, std::max(14.f, track.w * v), 14}, 7, accent(), light()); g_.circle(track.x + track.w * v, track.cy(), 18, kText);
    };
    float sw = (sl.w - 48 * 3) / 2;
    slider("c-light", sl.x + 48, sw, icon::sun_, L("Helligkeit", "Brightness"), st_.brightness, [this](float v) { st_.brightness = v; sys_.set_brightness(v); });
    slider("c-vol", sl.x + 96 + sw, sw, icon::volume_2_, L("Lautstärke", "Volume"), st_.volume, [this](float v) { st_.volume = v; sys_.set_volume(v); });
    y += 246;
    float w4 = (W - 3 * 28) / 4;
    if (tile("c-pad", {x, y, w4, 212}, icon::gamepad_2_, "Controller", "", false)) sys_.pair_controllers();
    if (tile("c-shot", {x + w4 + 28, y, w4, 212}, icon::camera_, "Screenshot", "", false)) { cc_ = false; shot_ = true; }
    if (tile("c-album", {x + 2 * (w4 + 28), y, w4, 212}, icon::image_, "Album", "", false)) { cc_ = false; go(Screen::Album); }
    if (tile("c-off", {x + 3 * (w4 + 28), y, w4, 212}, icon::power_, L("Ausschalten", "Power"), "", false)) power_menu();
    if (ui_.pressed(kB) || ui_.pressed(kPlus)) { snd(2); cc_ = false; }
    hint_bar({{"B", L("Schließen", "Close")}, {"A", L("Auswählen", "Select")}});
    g_.set_opacity(1); g_.set_offset(0, 0);
}

void App::draw_sheet() {
    ui_.set_layer(20);
    g_.fill({0, 0, kW, kH}, 0, {.01f, .005f, .03f, .72f});
    Rect p{410, 130, 1100, 820};
    g_.fill(p, 34, {.060f, .040f, .118f, .98f}, {.030f, .018f, .066f, .98f}); g_.border(p, 34, 2.2f, light(.6f), accent(.8f)); g_.glow(p, 34, 34, accent(.30f));
    g_.text(B, 40, p.x + 52, p.y + 84, sheet_title_, kText);
    auto v = sheet_rows_();
    rows("sheet", {p.x + 44, p.y + 126, p.w - 88, p.h - 166}, v);
    if (ui_.pressed(kB)) { snd(2); sheet_ = false; }
    hint_bar({{"B", L("Schließen", "Close")}, {"A", L("Ändern", "Change")}});
}

void App::draw_dialogs() {
    for (size_t n = 0; n < dialogs_.size(); n++) {
        auto d = dialogs_[n];
        ui_.set_layer(31 + int(n));
        if (n + 1 == dialogs_.size()) g_.fill({0, 0, kW, kH}, 0, {.01f, .005f, .03f, .70f}); else continue;
        auto lines = g_.wrap(M, 27, d.text, 780, 7);
        float bh = 78, gap = 14, h = 150 + float(lines.size()) * 40 + (lines.empty() ? 0 : 26) + float(d.options.size()) * (bh + gap) + 34;
        Rect p{520, 540 - h / 2, 880, h};
        g_.shadow(p, 34, 60, .6f);
        g_.fill(p, 34, {.068f, .046f, .130f, .99f}, {.032f, .020f, .070f, .99f}); g_.border(p, 34, 2.2f, light(.7f), accent(.8f)); g_.glow(p, 34, 36, accent(.32f));
        float tx = p.x + 50;
        if (d.icon) { g_.icon(d.icon, tx + 22, p.y + 78, 46, light()); tx += 66; }
        g_.text_in(B, 36, {tx, p.y + 50, p.r() - tx - 40, 56}, d.title, kText);
        float y = p.y + 156;
        for (auto &l : lines) { g_.text(M, 27, p.x + 50, y, l, kDim); y += 40; }
        y = p.b() - 34 - float(d.options.size()) * (bh + gap) + gap;
        for (size_t i = 0; i < d.options.size(); i++) {
            auto &o = d.options[i];
            if (button("dlg" + std::to_string(n) + "-" + std::to_string(i), {p.x + 44, y, p.w - 88, bh}, o.label, o.icon, i == 0 && d.options.size() > 1 && !o.danger && d.options.size() < 4, o.danger)) {
                dialogs_.erase(dialogs_.begin() + long(n));
                if (o.act) o.act();
                return;
            }
            y += bh + gap;
        }
        if (ui_.pressed(kB)) { snd(2); dialogs_.pop_back(); return; }
    }
}

void App::draw_keyboard() {
    ui_.set_layer(25);
    g_.fill({0, 0, kW, kH}, 0, {.01f, .005f, .03f, .78f});
    Rect p{250, 170, 1420, 760};
    g_.fill(p, 34, {.060f, .040f, .118f, .99f}, {.030f, .018f, .066f, .99f}); g_.border(p, 34, 2.2f, light(.6f), accent(.8f)); g_.glow(p, 34, 34, accent(.30f));
    g_.text(B, 36, p.x + 50, p.y + 72, kb_.title, kText);
    Rect f{p.x + 50, p.y + 100, p.w - 100, 86};
    g_.fill(f, 20, {.02f, .012f, .045f, 1}); g_.border(f, 20, 2, light(.5f));
    g_.push_clip(f);
    float tw = g_.measure(S, 34, kb_.text), off = std::max(0.f, tw - f.w + 70);
    g_.text(S, 34, f.x + 28 - off, f.cy() + 12, kb_.text, kText);
    if (std::fmod(now_, 1.0) < .55) g_.fill({f.x + 32 + tw - off, f.y + 20, 3, 46}, 1.5f, light());
    g_.pop_clip();
    static const char *de[] = {"1234567890ß", "qwertzuiopü", "asdfghjklöä", "yxcvbnm,.-"}, *en[] = {"1234567890-", "qwertyuiop'", "asdfghjkl:!", "zxcvbnm,.?"}, *sy[] = {"1234567890=", "!?&()[]+-_%", "@#*'/:;,.~$", "éèáàñçøåæ€"};
    auto **k = kb_.symbols ? sy : de_ ? de : en;
    auto add = [this](const std::string &s) { if (kb_.text.size() + s.size() <= 120) kb_.text += s; };
    auto del = [this] { while (!kb_.text.empty()) { auto c = uint8_t(kb_.text.back()); kb_.text.pop_back(); if ((c & 0xC0) != 0x80) break; } };
    float kw = 112, kh = 84, g = 9;
    ui_.default_focus(hash_id("k1-4"));
    for (int r = 0; r < 4; r++) {
        std::string_view s = k[r];
        float x = p.x + 50 + (r == 3 ? 56.f : 0);
        int c = 0;
        for (size_t i = 0; i < s.size(); c++) {
            size_t b = i; next_codepoint(s, i);
            std::string ch(s.substr(b, i - b));
            if (kb_.upper && !kb_.symbols) { if (ch.size() == 1) ch[0] = char(toupper(ch[0])); else if (ch == "ü") ch = "Ü"; else if (ch == "ö") ch = "Ö"; else if (ch == "ä") ch = "Ä"; }
            Rect q{x, p.y + 214 + float(r) * (kh + g), kw, kh};
            auto it = ui_.item(hash_id("k" + std::to_string(r) + "-" + std::to_string(c)), q);
            g_.fill(q, 16, {.115f, .088f, .190f, 1}, {.075f, .056f, .135f, 1}); g_.fill(q, 16, accent(.45f * it.t)); focus_frame(q, 16, it.t, it.press);
            g_.text(S, 34, q.cx(), q.cy() + 12, ch, kText, Align::Center);
            if (it.clicked) { add(ch); kb_.upper = false; snd(0); }
            x += kw + g;
        }
    }
    float y = p.y + 214 + 4 * (kh + g) + 6, x = p.x + 50;
    if (icon_button("k-up", {x, y, 150, kh}, icon::arrow_big_up_, kb_.upper)) kb_.upper = !kb_.upper;
    if (button("k-sym", {x + 162, y, 170, kh}, kb_.symbols ? "abc" : "#+é", 0)) kb_.symbols = !kb_.symbols;
    if (button("k-space", {x + 344, y, 500, kh}, L("Leertaste", "Space"), icon::space_)) add(" ");
    if (icon_button("k-del", {x + 856, y, 170, kh}, icon::delete_)) del();
    bool ok = button("k-ok", {x + 1038, y, 282, kh}, "OK", icon::check_, true);
    if (ui_.pressed(kY)) add(" ");
    if (ui_.pressed(kX)) { del(); snd(0); }
    if (ui_.pressed(kL)) kb_.upper = !kb_.upper;
    if (ui_.pressed(kB)) { snd(2); kb_.open = false; }
    if (ok || ui_.pressed(kPlus)) { kb_.open = false; auto d = kb_.done; auto t = kb_.text; if (d) d(t); }
    hint_bar({{"X", L("Löschen", "Delete")}, {"Y", L("Leertaste", "Space")}, {"B", L("Abbrechen", "Cancel")}, {"+", "OK"}});
}

void App::draw_toasts() {
    float y = 134;
    for (size_t i = 0; i < toasts_.size();) {
        auto &t = toasts_[i];
        t.t += dt_;
        if (t.t > 4.2f) { toasts_.erase(toasts_.begin() + long(i)); continue; }
        float a = std::min({1.f, t.t * 6, (4.2f - t.t) * 4});
        float w = std::min(900.f, g_.measure(S, 26, t.text) + 118);
        Rect r{kRightX - w + (1 - a) * 60, y, w, 76};
        g_.set_opacity(a);
        g_.shadow(r, 22, 30, .5f); g_.fill(r, 22, {.090f, .062f, .165f, .97f}, {.050f, .032f, .100f, .97f}); g_.border(r, 22, 2, light(.6f), accent(.6f));
        g_.icon(t.icon, r.x + 46, r.cy(), 34, light()); g_.text_in(S, 26, {r.x + 82, r.y, r.w - 104, r.h}, t.text, kText);
        g_.set_opacity(1);
        y += 90; i++;
    }
}

}
