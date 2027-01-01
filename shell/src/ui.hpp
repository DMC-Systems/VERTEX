// SPDX-License-Identifier: GPL-2.0-only
// Immediate-mode focus handling. Widgets announce their rectangle every
// frame; direction keys pick the nearest one, touch activates directly.
#pragma once
#include "gfx.hpp"
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace vertex {

enum Button : uint32_t { kA = 1, kB = 2, kX = 4, kY = 8, kL = 16, kR = 32, kPlus = 64, kMinus = 128, kUp = 256, kDown = 512, kLeft = 1024, kRight = 2048, kZL = 4096, kZR = 8192 };

struct Input {
    uint32_t down = 0, held = 0;             // down includes key repeat for directions
    bool touch = false; float tx = 0, ty = 0;
    float scroll = 0;                        // right stick, -1..1
};

using Id = uint32_t;
constexpr Id hash_id(std::string_view s) { uint32_t h = 2166136261u; for (char c : s) h = (h ^ uint8_t(c)) * 16777619u; return h ? h : 1; }

struct Item { bool focused = false, clicked = false; float t = 0, press = 0; };   // t: eased focus 0..1

class Ui {
public:
    void begin(const Input &in, float dt);
    void end();                              // moves the focus

    // Widgets of the highest layer get the input, the others stay visible.
    void set_layer(int l) { layer_ = l; }
    Item item(Id id, Rect r, bool scrollable = false);
    bool pressed(Button b);                  // consumed by the first caller of the active layer
    void focus(Id id) { focus_[layer_] = id; force_ = true; }
    Id focused() const { auto it = focus_.find(top_); return it == focus_.end() ? 0 : it->second; }
    bool is_focused(Id id) const { return focused() == id; }
    // Also where the focus lands when the focused widget disappears.
    void default_focus(Id id) { if (active()) fallback_ = id; if (!focus_.count(layer_) || !focus_[layer_]) focus_[layer_] = id; }
    void clear_focus(int layer) { focus_.erase(layer); }
    // The rest of the old screen may still run this frame, so the base layer
    // forgets its focus only at end().
    void new_screen() { reset_ = true; }
    void set_top(int l) { top_ = l; }
    bool active() const { return layer_ == top_; }

    // Smoothly follows a target; keyed, so callers need no state.
    float anim(Id id, float target, float speed = 14);
    void snap(Id id, float v) { anims_[id] = v; }
    // Scroll offset that keeps [a, a+len] visible inside a view of size `view`.
    float scroll_to(Id id, Rect view, float a, float len, float content, float margin = 60);
    // Horizontal slider: returns true when v changed.
    bool slide(Id id, Rect r, float &v, float step = .05f);
    bool touching(Rect r) const { return in_.touch && r.has(in_.tx, in_.ty); }
    const Input &input() const { return in_; }
    float dt() const { return dt_; }
    bool moved() const { return moved_; }
    bool using_touch() const { return touch_mode_; }

private:
    struct Entry { Id id; Rect r; bool scrollable; };
    std::vector<Entry> items_;
    std::map<int, Id> focus_;
    std::unordered_map<Id, float> anims_, scroll_;
    Input in_, prev_;
    float dt_ = 0, sx_ = 0, sy_ = 0, press_t_ = 0;
    int layer_ = 0, top_ = 0;
    bool force_ = false, reset_ = false, moved_ = false, dragging_ = false, tap_ = false, touch_mode_ = false;
    Id press_id_ = 0, fallback_ = 0;
    int missing_ = 0;
};

}
