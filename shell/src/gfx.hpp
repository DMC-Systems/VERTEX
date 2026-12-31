// SPDX-License-Identifier: GPL-2.0-only
// Small batched 2D renderer on OpenGL ES 3.0. All coordinates are in a
// virtual 1920x1080 canvas; text is rasterised at the real output size, so
// it stays sharp at 720p handheld and 1080p docked.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct stbtt_fontinfo;

namespace vertex {

constexpr float kW = 1920, kH = 1080;

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float r() const { return x + w; }
    float b() const { return y + h; }
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
    bool has(float px, float py) const { return px >= x && py >= y && px < r() && py < b(); }
    Rect grow(float d) const { return {x - d, y - d, w + 2 * d, h + 2 * d}; }
};

struct Color {
    float r = 1, g = 1, b = 1, a = 1;
    static Color hex(uint32_t rgb, float a = 1) { return {float(rgb >> 16 & 255) / 255, float(rgb >> 8 & 255) / 255, float(rgb & 255) / 255, a}; }
    Color alpha(float f) const { return {r, g, b, a * f}; }
    Color mix(Color o, float t) const { return {r + (o.r - r) * t, g + (o.g - g) * t, b + (o.b - b) * t, a + (o.a - a) * t}; }
};

enum class Face : uint8_t { Medium, SemiBold, Bold, Icons, Count };
enum class Align { Left, Center, Right };

struct Texture { uint32_t id = 0; int w = 0, h = 0; explicit operator bool() const { return id != 0; } };

class Gfx {
public:
    bool init(const std::string &asset_dir);
    void shutdown();
    void set_fallback_font(std::vector<uint8_t> data);  // glyphs Inter does not have
    const std::string &error() const { return error_; }

    // out_* describe the glViewport of the final image inside framebuffer 0.
    void begin(int out_x, int out_y, int out_w, int out_h, uint32_t target_fbo = 0);
    void end();
    void resume();                                               // begin() again after foreign GL code

    void background(double time, float strength, Color accent);
    void fill(Rect r, float radius, Color c) { fill(r, radius, c, c); }
    void fill(Rect r, float radius, Color top, Color bottom);
    void fill_h(Rect r, float radius, Color left, Color right);
    void border(Rect r, float radius, float width, Color c) { border(r, radius, width, c, c); }
    void border(Rect r, float radius, float width, Color top, Color bottom);
    void glow(Rect r, float radius, float size, Color c);        // light outside the shape
    void inner_glow(Rect r, float radius, float size, Color c);
    void shadow(Rect r, float radius, float size, float alpha);
    void line(float x0, float x1, float y, Color c) { fill({x0, y, x1 - x0, 1.5f}, 0, c); }
    void circle(float cx, float cy, float rad, Color c) { fill({cx - rad, cy - rad, 2 * rad, 2 * rad}, rad, c); }

    // Covers the rectangle ("object-fit: cover"); focus_y moves the crop.
    void image(const Texture &t, Rect r, float radius, float alpha = 1, float focus_y = .5f);
    void image_fade(const Texture &t, Rect r, float radius, float a_left, float a_right, float focus_y = .5f);
    void image_contain(const Texture &t, Rect r, float alpha = 1);

    float text(Face f, float size, float x, float baseline, std::string_view s, Color c, Align a = Align::Left);
    // Vertically centred in r, shortened with an ellipsis when too long.
    void text_in(Face f, float size, Rect r, std::string_view s, Color c, Align a = Align::Left);
    float measure(Face f, float size, std::string_view s);
    std::string ellipsize(Face f, float size, std::string_view s, float max_w);
    std::vector<std::string> wrap(Face f, float size, std::string_view s, float max_w, size_t max_lines);
    void icon(uint32_t cp, float cx, float cy, float size, Color c);

    void push_clip(Rect r);
    void pop_clip();
    void set_opacity(float a) { opacity_ = a; }
    void set_offset(float x, float y) { ox_ = x; oy_ = y; }

    Texture upload(const uint8_t *rgba, int w, int h, bool mipmaps);
    void destroy(Texture &t);
    // Copies what has been drawn so far, blurred, for overlays.
    void capture_blur();
    void draw_blur(float alpha);
    bool read_pixels(std::vector<uint8_t> &rgb, int &w, int &h);
    void flush();
    int draw_calls() const { return draws_; }

private:
    struct V { float x, y, u, v, lx, ly, hx, hy, rad, p0, mode, add; uint8_t c[4]; };
    struct Glyph { float u0, v0, u1, v1; int w, h, ox, oy; float adv; bool drawable; };
    struct Font { std::vector<uint8_t> data; stbtt_fontinfo *info = nullptr; float ascent = 0; };
    struct Target { uint32_t fbo = 0, tex = 0; int w = 0, h = 0; };

    void quad(Rect q, Rect shape, float rad, float p0, float mode, const Color c[4], float u0, float v0, float u1, float v1, bool additive);
    void use_texture(uint32_t t);
    const Glyph *glyph(Face f, int px, uint32_t cp);
    bool add_font(Font &f, std::vector<uint8_t> data);
    const Font &pick(Face f, uint32_t cp) const;
    uint32_t program(const char *vs, const char *fs);
    bool make_target(Target &t, int w, int h);
    void apply_clip();

    std::string error_;
    uint32_t prog_ = 0, bg_prog_ = 0, blit_prog_ = 0, blur_prog_ = 0, vao_ = 0, vbo_ = 0, ibo_ = 0, empty_vao_ = 0, atlas_ = 0, cur_tex_ = 0, white_ = 0;
    int u_scale_ = -1, u_bg_ = -1, u_bg2_ = -1, u_blit_ = -1, u_blur_ = -1;
    Target bg_, blur_a_, blur_b_, copy_;
    std::vector<V> verts_;
    Font fonts_[size_t(Face::Count)], fallback_;
    std::unordered_map<uint64_t, Glyph> glyphs_;
    std::unordered_map<uint64_t, float> advances_;
    int ax_ = 1, ay_ = 1, arow_ = 0;
    int vx_ = 0, vy_ = 0, vw_ = 1920, vh_ = 1080;
    uint32_t fbo_ = 0;
    float scale_ = 1, opacity_ = 1, ox_ = 0, oy_ = 0;
    std::vector<Rect> clips_;
    int draws_ = 0, draws_now_ = 0;
};

uint32_t next_codepoint(std::string_view s, size_t &i);

}
