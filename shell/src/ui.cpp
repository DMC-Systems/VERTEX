// SPDX-License-Identifier: GPL-2.0-only
#include "ui.hpp"
#include <algorithm>
#include <cmath>

namespace vertex {

void Ui::begin(const Input &in, float dt) {
    prev_ = in_; in_ = in; dt_ = dt;
    items_.clear(); fallback_ = 0;
    moved_ = false; tap_ = false;
    if (in_.touch && !prev_.touch) { sx_ = in_.tx; sy_ = in_.ty; dragging_ = false; touch_mode_ = true; }
    if (in_.touch && std::hypot(in_.tx - sx_, in_.ty - sy_) > 24) dragging_ = true;
    if (!in_.touch && prev_.touch && !dragging_) { tap_ = true; in_.tx = prev_.tx; in_.ty = prev_.ty; }
    if (in_.down) touch_mode_ = false;
    press_t_ = std::max(0.f, press_t_ - dt * 6);
}

Item Ui::item(Id id, Rect r, bool scrollable) {
    Item it;
    bool on = active();
    if (on) items_.push_back({id, r, scrollable});
    it.focused = on && focused() == id;
    if (on && tap_ && r.has(sx_, sy_)) { focus_[layer_] = id; it.clicked = true; tap_ = false; press_id_ = id; press_t_ = 1; }
    if (it.focused && (in_.down & kA)) { it.clicked = true; in_.down &= ~uint32_t(kA); press_id_ = id; press_t_ = 1; }
    it.t = anim(id ^ 0x5bd1e995u, focused() == id && on ? 1.f : 0.f, 18);
    it.press = press_id_ == id ? press_t_ : 0;
    return it;
}

bool Ui::pressed(Button b) {
    if (!active() || !(in_.down & b)) return false;
    in_.down &= ~uint32_t(b);
    return true;
}

void Ui::end() {
    if (reset_) { reset_ = false; focus_.erase(0); if (top_ == 0) return; }
    auto cur = std::find_if(items_.begin(), items_.end(), [&](auto &e) { return e.id == focused(); });
    if (cur == items_.end()) {
        // The focused widget disappeared: take the first one, but give a new
        // screen one frame to declare its own default.
        if (!items_.empty() && !force_ && ++missing_ >= 2) { focus_[top_] = std::any_of(items_.begin(), items_.end(), [&](auto &e) { return e.id == fallback_; }) ? fallback_ : items_.front().id; missing_ = 0; }
        force_ = false;
        return;
    }
    force_ = false; missing_ = 0;
    struct Dir { uint32_t b; int dx, dy; };
    for (auto d : {Dir{kUp, 0, -1}, Dir{kDown, 0, 1}, Dir{kLeft, -1, 0}, Dir{kRight, 1, 0}}) {
        if (!(in_.down & d.b)) continue;
        const auto &c = cur->r;
        const Entry *best = nullptr;
        float bs = 1e9f;
        for (auto &e : items_) {
            if (e.id == cur->id) continue;
            const auto &r = e.r;
            float along, side;
            if (d.dx) {
                if ((r.cx() - c.cx()) * float(d.dx) <= 4) continue;
                along = d.dx > 0 ? r.x - c.r() : c.x - r.r();
                side = std::max({0.f, r.y - c.b(), c.y - r.b()});
                if (side > 0 && along < -8) continue;
                side += std::abs(r.cy() - c.cy()) * .15f;
            } else {
                if ((r.cy() - c.cy()) * float(d.dy) <= 4) continue;
                along = d.dy > 0 ? r.y - c.b() : c.y - r.b();
                side = std::max({0.f, r.x - c.r(), c.x - r.r()});
                if (along < -8) continue;
                side += std::abs(r.cx() - c.cx()) * .15f;
            }
            float s = std::max(0.f, along) + side * 2.5f;
            if (s < bs) { bs = s; best = &e; }
        }
        if (best) { focus_[top_] = best->id; moved_ = true; }
        break;
    }
}

float Ui::anim(Id id, float target, float speed) {
    auto [it, fresh] = anims_.try_emplace(id, target);
    if (!fresh) {
        it->second += (target - it->second) * (1 - std::exp(-speed * dt_));
        if (std::abs(target - it->second) < .0008f * std::max(1.f, std::abs(target))) it->second = target;
    }
    return it->second;
}

float Ui::scroll_to(Id id, Rect area, float a, float len, float content, float margin) {
    float view = area.h;
    float &s = scroll_[id];
    float max_s = std::max(0.f, content - view);
    if (!touch_mode_) {
        if (a - margin < s) s = a - margin;
        if (a + len + margin > s + view) s = a + len + margin - view;
    }
    if (active() && in_.touch && prev_.touch && dragging_ && area.has(sx_, sy_)) s -= in_.ty - prev_.ty;
    if (active()) s += in_.scroll * 1600 * dt_;
    s = std::clamp(s, 0.f, max_s);
    return anim(id ^ 0x9e3779b9u, s, 16);
}

bool Ui::slide(Id id, Rect r, float &v, float step) {
    float old = v;
    if (active() && focused() == id) {
        if (in_.down & kLeft) { v -= step; in_.down &= ~uint32_t(kLeft); }
        if (in_.down & kRight) { v += step; in_.down &= ~uint32_t(kRight); }
    }
    if (active() && in_.touch && r.grow(26).has(sx_, sy_)) { v = (in_.tx - r.x) / r.w; dragging_ = true; }
    v = std::clamp(v, 0.f, 1.f);
    return v != old;
}

}
