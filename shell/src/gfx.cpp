// SPDX-License-Identifier: GPL-2.0-only
#include "gfx.hpp"
#include <vertex/util.hpp>
#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include <stb_truetype.h>
#pragma GCC diagnostic pop

namespace vertex {

namespace {

constexpr int kAtlas = 2048;
constexpr size_t kMaxQuads = 4096;

const char *kVs = R"(#version 300 es
layout(location=0) in vec2 a_pos; layout(location=1) in vec2 a_uv;
layout(location=2) in vec4 a_shape; layout(location=3) in vec4 a_par;
layout(location=4) in vec4 a_col;
uniform vec3 u_scale;
out vec2 v_uv; out vec4 v_col; out vec2 v_local;
flat out vec2 v_half; flat out vec4 v_par;
void main(){ v_uv=a_uv; v_col=a_col; v_local=a_shape.xy; v_half=a_shape.zw; v_par=a_par;
 gl_Position=vec4(a_pos.x*2.0/1920.0-1.0, 1.0-a_pos.y*2.0/1080.0, 0.0, 1.0); })";

// v_par: corner radius, parameter, mode, additive
const char *kFs = R"(#version 300 es
precision highp float;
uniform sampler2D u_tex; uniform sampler2D u_glyph; uniform vec3 u_scale;
in vec2 v_uv; in vec4 v_col; in vec2 v_local; flat in vec2 v_half; flat in vec4 v_par;
out vec4 o;
float box(vec2 p, vec2 b, float r){ vec2 q=abs(p)-b+r; return min(max(q.x,q.y),0.0)+length(max(q,0.0))-r; }
void main(){
 int m=int(v_par.z+0.5); vec4 c=v_col;
 if(m==2){ c.a*=texture(u_glyph,v_uv).r; }
 else {
  float d=box(v_local,v_half,v_par.x)*u_scale.x;
  float in_=clamp(0.5-d,0.0,1.0), s=v_par.y*u_scale.x;
  if(m==0) c.a*=in_;
  else if(m==1){ vec4 t=texture(u_tex,v_uv); c=vec4(t.rgb*c.rgb,t.a*c.a*in_); }
  else if(m==3) c.a*=clamp(0.5-(abs(d+s*0.5)-s*0.5),0.0,1.0);
  else if(m==4){ float g=clamp(1.0-max(d,0.0)/s,0.0,1.0); c.a*=g*g*g*(1.0-in_); }
  else if(m==5){ float g=clamp(1.0+min(d,0.0)/s,0.0,1.0); c.a*=g*g*in_; }
  else if(m==6){ float g=clamp(0.5-d/(2.0*s),0.0,1.0); c.a*=g*g; }
 }
 o=vec4(c.rgb*c.a, c.a*(1.0-v_par.w));
})";

const char *kFull = R"(#version 300 es
out vec2 v_uv;
void main(){ v_uv=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2)); gl_Position=vec4(v_uv*2.0-1.0,0.0,1.0); })";

// Dark base with slow folds of violet light, as in the concept artwork.
const char *kBg = R"(#version 300 es
precision highp float;
uniform vec4 u_a; uniform vec4 u_c; in vec2 v_uv; out vec4 o;
float fold(vec2 p, float y, float w, float soft){ float d=p.y-y;
 float edge=exp(-abs(d)/w); float veil=d<0.0?exp(d/soft):0.0; return edge*0.85+veil*0.32; }
void main(){
 vec2 p=vec2(v_uv.x*1.7778,v_uv.y); float t=u_a.x*0.12, k=u_a.y;
 vec3 base=mix(vec3(0.010,0.006,0.032),vec3(0.022,0.010,0.058),smoothstep(0.0,1.0,v_uv.x*0.5+(1.0-v_uv.y)*0.5));
 vec3 v=u_c.rgb, deep=v*vec3(0.42,0.30,0.72);
 float right=smoothstep(0.75,1.75,p.x), left=smoothstep(0.75,0.0,p.x);
 float a=fold(p,-0.36+0.42*pow(p.x,1.55)+0.030*sin(t+p.x*2.1),0.0035+0.006*right,0.22);
 float b=fold(p,-0.52+0.47*pow(p.x,1.60)+0.035*sin(t*0.8+1.7+p.x*1.7),0.0030+0.009*right,0.17);
 float c=fold(p,-0.20+0.30*pow(p.x,1.90)+0.040*sin(t*0.6+3.1+p.x*1.3),0.0022,0.30);
 float e=fold(vec2(p.x,1.0-p.y),0.98-1.75*pow(p.x+0.02,0.62)+0.030*sin(t*0.7+0.6+p.x*3.0),0.0030+0.004*left,0.16);
 vec3 col=base;
 col+=(v*a*0.95+deep*b*1.1)*right*k + deep*c*0.35*right*k;
 col+=(v*e*0.75)*left*k;
 float cr=exp(-length((p-vec2(1.78,0.0))*vec2(0.9,1.3))*2.3), cl=exp(-length((p-vec2(0.0,0.62))*vec2(1.7,1.2))*3.4);
 col+=deep*cr*(0.25+0.45*k)+deep*cl*0.28*k;
 o=vec4(col,1.0); })";

const char *kBlit = R"(#version 300 es
precision highp float; uniform sampler2D u_tex; uniform vec2 u_p; in vec2 v_uv; out vec4 o;
void main(){ vec3 c=texture(u_tex,v_uv).rgb; vec2 q=gl_FragCoord.xy;
 float n=fract(52.9829189*fract(dot(q,vec2(0.06711056,0.00583715))));
 o=vec4((c+(n-0.5)/255.0)*u_p.x,u_p.x); })";

const char *kBlur = R"(#version 300 es
precision highp float; uniform sampler2D u_tex; uniform vec2 u_d; in vec2 v_uv; out vec4 o;
void main(){ vec3 c=texture(u_tex,v_uv).rgb*0.2270;
 c+=(texture(u_tex,v_uv+u_d*1.3846).rgb+texture(u_tex,v_uv-u_d*1.3846).rgb)*0.3162;
 c+=(texture(u_tex,v_uv+u_d*3.2308).rgb+texture(u_tex,v_uv-u_d*3.2308).rgb)*0.0703;
 o=vec4(c,1.0); })";

}

uint32_t next_codepoint(std::string_view s, size_t &i) {
    auto c = uint8_t(s[i++]);
    if (c < 0x80) return c;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (!n) return 0xFFFD;
    uint32_t cp = c & (0x3F >> n);
    while (n--) {
        if (i >= s.size() || (uint8_t(s[i]) & 0xC0) != 0x80) return 0xFFFD;
        cp = cp << 6 | (uint8_t(s[i++]) & 0x3F);
    }
    return cp;
}

uint32_t Gfx::program(const char *vs, const char *fs) {
    auto p = glCreateProgram();
    for (auto [type, src] : {std::pair{GL_VERTEX_SHADER, vs}, {GL_FRAGMENT_SHADER, fs}}) {
        auto s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512] = ""; glGetShaderInfoLog(s, sizeof log, nullptr, log); error_ = std::string("shader: ") + log; }
        glAttachShader(p, s);
        glDeleteShader(s);
    }
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { if (error_.empty()) error_ = "shader link"; glDeleteProgram(p); return 0; }
    return p;
}

bool Gfx::make_target(Target &t, int w, int h) {
    if (t.fbo && t.w == w && t.h == h) return true;
    if (!t.fbo) glGenFramebuffers(1, &t.fbo);
    if (t.tex) glDeleteTextures(1, &t.tex);
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGB10_A2, w, h);
    for (auto p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR);
    for (auto p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    t.w = w; t.h = h;
    cur_tex_ = 0;
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

bool Gfx::add_font(Font &f, std::vector<uint8_t> data) {
    f.data = std::move(data);
    if (!f.info) f.info = new stbtt_fontinfo;
    int off = f.data.size() > 12 ? stbtt_GetFontOffsetForIndex(f.data.data(), 0) : -1;
    if (off < 0 || !stbtt_InitFont(f.info, f.data.data(), off)) { delete f.info; f.info = nullptr; f.data.clear(); return false; }
    return true;
}

void Gfx::set_fallback_font(std::vector<uint8_t> data) { add_font(fallback_, std::move(data)); }

bool Gfx::init(const std::string &dir) {
    const char *files[] = {"Inter-Medium.otf", "Inter-SemiBold.otf", "Inter-Bold.otf", "icons.ttf"};
    for (size_t i = 0; i < 4; i++) {
        std::string d;
        if (!read_file(dir + "/" + files[i], d) || !add_font(fonts_[i], {d.begin(), d.end()})) { error_ = std::string("font ") + files[i]; return false; }
    }
    prog_ = program(kVs, kFs); bg_prog_ = program(kFull, kBg); blit_prog_ = program(kFull, kBlit); blur_prog_ = program(kFull, kBlur);
    if (!prog_ || !bg_prog_ || !blit_prog_ || !blur_prog_) return false;
    u_scale_ = glGetUniformLocation(prog_, "u_scale");
    u_bg_ = glGetUniformLocation(bg_prog_, "u_a"); u_bg2_ = glGetUniformLocation(bg_prog_, "u_c");
    u_blit_ = glGetUniformLocation(blit_prog_, "u_p"); u_blur_ = glGetUniformLocation(blur_prog_, "u_d");
    glUseProgram(prog_);
    glUniform1i(glGetUniformLocation(prog_, "u_tex"), 0);
    glUniform1i(glGetUniformLocation(prog_, "u_glyph"), 1);

    glGenVertexArrays(1, &empty_vao_);
    glGenVertexArrays(1, &vao_); glGenBuffers(1, &vbo_); glGenBuffers(1, &ibo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, kMaxQuads * 4 * sizeof(V), nullptr, GL_STREAM_DRAW);
    std::vector<uint16_t> idx(kMaxQuads * 6);
    for (size_t i = 0; i < kMaxQuads; i++) { const int o[] = {0, 1, 2, 2, 1, 3}; for (int k = 0; k < 6; k++) idx[i * 6 + k] = uint16_t(i * 4 + o[k]); }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * 2), idx.data(), GL_STATIC_DRAW);
    auto at = [](GLuint i, int n, GLenum t, bool norm, size_t off) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, n, t, norm, sizeof(V), reinterpret_cast<void *>(off)); };
    at(0, 2, GL_FLOAT, false, offsetof(V, x)); at(1, 2, GL_FLOAT, false, offsetof(V, u));
    at(2, 4, GL_FLOAT, false, offsetof(V, lx)); at(3, 4, GL_FLOAT, false, offsetof(V, rad));
    at(4, 4, GL_UNSIGNED_BYTE, true, offsetof(V, c));
    glBindVertexArray(0);

    glGenTextures(1, &atlas_);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    std::vector<uint8_t> zero(kAtlas * kAtlas);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kAtlas, kAtlas, 0, GL_RED, GL_UNSIGNED_BYTE, zero.data());
    for (auto p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR);
    for (auto p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
    const uint8_t w[4] = {255, 255, 255, 255};
    white_ = upload(w, 1, 1, false).id;
    verts_.reserve(kMaxQuads * 4);
    return error_.empty();
}

void Gfx::shutdown() {
    for (auto p : {prog_, bg_prog_, blit_prog_, blur_prog_}) if (p) glDeleteProgram(p);
    for (auto *t : {&bg_, &blur_a_, &blur_b_, &copy_}) { if (t->fbo) glDeleteFramebuffers(1, &t->fbo); if (t->tex) glDeleteTextures(1, &t->tex); *t = {}; }
    glDeleteTextures(1, &atlas_); glDeleteTextures(1, &white_);
    glDeleteBuffers(1, &vbo_); glDeleteBuffers(1, &ibo_); glDeleteVertexArrays(1, &vao_); glDeleteVertexArrays(1, &empty_vao_);
    for (auto &f : fonts_) { delete f.info; f = {}; }
    delete fallback_.info; fallback_ = {};
    prog_ = bg_prog_ = blit_prog_ = blur_prog_ = 0;
}

void Gfx::begin(int x, int y, int w, int h, uint32_t fbo) {
    float s = float(h) / kH;
    if (s != scale_) { glyphs_.clear(); ax_ = ay_ = 1; arow_ = 0; scale_ = s; }
    // Restart the atlas between frames when it is nearly full.
    if (ay_ + arow_ > kAtlas - 260) { glyphs_.clear(); ax_ = ay_ = 1; arow_ = 0; }
    vx_ = x; vy_ = y; vw_ = w; vh_ = h; fbo_ = fbo;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(x, y, w, h);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, atlas_);
    glActiveTexture(GL_TEXTURE0);
    verts_.clear(); clips_.clear();
    opacity_ = 1; ox_ = oy_ = 0; draws_now_ = 0; cur_tex_ = 0;
}

void Gfx::end() {
    flush();
    glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND);
    glBindVertexArray(0); glUseProgram(0);
    draws_ = draws_now_;
}

void Gfx::resume() { begin(vx_, vy_, vw_, vh_, fbo_); }

void Gfx::flush() {
    if (verts_.empty()) return;
    glUseProgram(prog_);
    glUniform3f(u_scale_, scale_, 0, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, cur_tex_ ? cur_tex_ : white_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, kMaxQuads * 4 * sizeof(V), nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(verts_.size() * sizeof(V)), verts_.data());
    glDrawElements(GL_TRIANGLES, GLsizei(verts_.size() / 4 * 6), GL_UNSIGNED_SHORT, nullptr);
    verts_.clear();
    draws_now_++;
}

void Gfx::use_texture(uint32_t t) { if (cur_tex_ != t) { flush(); cur_tex_ = t; } }

void Gfx::quad(Rect q, Rect s, float rad, float p0, float mode, const Color c[4], float u0, float v0, float u1, float v1, bool add) {
    if (verts_.size() >= kMaxQuads * 4) flush();
    q.x += ox_; q.y += oy_; s.x += ox_; s.y += oy_;
    if (q.x > kW || q.y > kH || q.r() < 0 || q.b() < 0) return;
    rad = std::min({rad, s.w / 2, s.h / 2});
    for (int i = 0; i < 4; i++) {
        V v;
        v.x = i & 1 ? q.r() : q.x; v.y = i & 2 ? q.b() : q.y;
        v.u = i & 1 ? u1 : u0; v.v = i & 2 ? v1 : v0;
        v.lx = v.x - s.cx(); v.ly = v.y - s.cy(); v.hx = s.w / 2; v.hy = s.h / 2;
        v.rad = rad; v.p0 = p0; v.mode = mode; v.add = add ? 1.f : 0.f;
        auto b = [](float f) { return uint8_t(std::clamp(f, 0.f, 1.f) * 255 + .5f); };
        v.c[0] = b(c[i].r); v.c[1] = b(c[i].g); v.c[2] = b(c[i].b); v.c[3] = b(c[i].a * opacity_);
        verts_.push_back(v);
    }
}

void Gfx::fill(Rect r, float rad, Color a, Color b) { const Color c[] = {a, a, b, b}; quad(r.grow(1), r, rad, 0, 0, c, 0, 0, 0, 0, false); }
void Gfx::fill_h(Rect r, float rad, Color a, Color b) { const Color c[] = {a, b, a, b}; quad(r.grow(1), r, rad, 0, 0, c, 0, 0, 0, 0, false); }
void Gfx::border(Rect r, float rad, float w, Color a, Color b) { const Color c[] = {a, a, b, b}; quad(r.grow(1), r, rad, w, 3, c, 0, 0, 0, 0, false); }
void Gfx::glow(Rect r, float rad, float size, Color a) { const Color c[] = {a, a, a, a}; quad(r.grow(size), r, rad, size, 4, c, 0, 0, 0, 0, true); }
void Gfx::inner_glow(Rect r, float rad, float size, Color a) { const Color c[] = {a, a, a, a}; quad(r.grow(1), r, rad, size, 5, c, 0, 0, 0, 0, true); }
void Gfx::shadow(Rect r, float rad, float size, float al) { Color k{0, 0, 0, al}; const Color c[] = {k, k, k, k}; quad(r.grow(size), r, rad, size, 6, c, 0, 0, 0, 0, false); }

void Gfx::image_fade(const Texture &t, Rect r, float rad, float al, float ar, float fy) {
    if (!t || r.w <= 0 || r.h <= 0) return;
    use_texture(t.id);
    float ia = float(t.w) / float(t.h), ra = r.w / r.h, u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (ia > ra) { float k = ra / ia; u0 = (1 - k) / 2; u1 = u0 + k; }
    else { float k = ia / ra; v0 = (1 - k) * fy; v1 = v0 + k; }
    Color l{1, 1, 1, al}, h{1, 1, 1, ar};
    const Color c[] = {l, h, l, h};
    quad(r, r, rad, 0, 1, c, u0, v0, u1, v1, false);
}
void Gfx::image(const Texture &t, Rect r, float rad, float a, float fy) { image_fade(t, r, rad, a, a, fy); }
void Gfx::image_contain(const Texture &t, Rect r, float a) {
    if (!t) return;
    float k = std::min(r.w / float(t.w), r.h / float(t.h)), w = float(t.w) * k, h = float(t.h) * k;
    image(t, {r.cx() - w / 2, r.cy() - h / 2, w, h}, 0, a);
}

const Gfx::Font &Gfx::pick(Face f, uint32_t cp) const {
    const auto &p = fonts_[size_t(f)];
    if (f == Face::Icons || !fallback_.info || stbtt_FindGlyphIndex(p.info, int(cp))) return p;
    return stbtt_FindGlyphIndex(fallback_.info, int(cp)) ? fallback_ : p;
}

const Gfx::Glyph *Gfx::glyph(Face f, int px, uint32_t cp) {
    uint64_t key = uint64_t(f) << 60 | uint64_t(px) << 32 | cp;
    if (auto it = glyphs_.find(key); it != glyphs_.end()) return &it->second;
    const auto &font = pick(f, cp);
    float s = stbtt_ScaleForMappingEmToPixels(font.info, float(px));
    int gi = stbtt_FindGlyphIndex(font.info, int(cp)), adv = 0, lsb = 0, x0, y0, x1, y1;
    if (!gi && f != Face::Icons) gi = stbtt_FindGlyphIndex(font.info, '?');
    stbtt_GetGlyphHMetrics(font.info, gi, &adv, &lsb);
    stbtt_GetGlyphBitmapBox(font.info, gi, s, s, &x0, &y0, &x1, &y1);
    Glyph g{};
    g.adv = float(adv) * s; g.w = x1 - x0; g.h = y1 - y0; g.ox = x0; g.oy = y0;
    if (g.w > 0 && g.h > 0 && g.w < 1000 && g.h < 1000) {
        if (ax_ + g.w + 1 >= kAtlas) { ax_ = 1; ay_ += arow_ + 1; arow_ = 0; }
        if (ay_ + g.h + 1 < kAtlas) {
            std::vector<uint8_t> bmp(size_t(g.w * g.h));
            stbtt_MakeGlyphBitmap(font.info, bmp.data(), g.w, g.h, g.w, s, s, gi);
            glActiveTexture(GL_TEXTURE1);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexSubImage2D(GL_TEXTURE_2D, 0, ax_, ay_, g.w, g.h, GL_RED, GL_UNSIGNED_BYTE, bmp.data());
            glActiveTexture(GL_TEXTURE0);
            g.u0 = float(ax_) / kAtlas; g.v0 = float(ay_) / kAtlas; g.u1 = float(ax_ + g.w) / kAtlas; g.v1 = float(ay_ + g.h) / kAtlas;
            g.drawable = true;
            ax_ += g.w + 1; arow_ = std::max(arow_, g.h);
        }
    }
    return &glyphs_.emplace(key, g).first->second;
}

float Gfx::measure(Face f, float size, std::string_view s) {
    float w = 0;
    for (size_t i = 0; i < s.size();) {
        auto cp = next_codepoint(s, i);
        uint64_t key = uint64_t(f) << 32 | cp;
        auto it = advances_.find(key);
        if (it == advances_.end()) {
            const auto &font = pick(f, cp);
            int adv = 0, lsb = 0;
            stbtt_GetGlyphHMetrics(font.info, stbtt_FindGlyphIndex(font.info, int(cp)), &adv, &lsb);
            it = advances_.emplace(key, float(adv) * stbtt_ScaleForMappingEmToPixels(font.info, 1000)).first;
        }
        w += it->second * size / 1000;
    }
    return w;
}

float Gfx::text(Face f, float size, float x, float y, std::string_view s, Color c, Align a) {
    float w = measure(f, size, s);
    if (a == Align::Center) x -= w / 2;
    if (a == Align::Right) x -= w;
    int px = std::max(1, int(std::lround(size * scale_)));
    float pen = x, inv = 1 / scale_;
    float by = std::round((y + oy_) * scale_) * inv - oy_;
    const Color cc[] = {c, c, c, c};
    for (size_t i = 0; i < s.size();) {
        auto cp = next_codepoint(s, i);
        const auto *g = glyph(f, px, cp);
        if (g->drawable) {
            float gx = (std::round((pen + ox_) * scale_) + float(g->ox)) * inv - ox_, gy = by + float(g->oy) * inv;
            Rect r{gx, gy, float(g->w) * inv, float(g->h) * inv};
            quad(r, r, 0, 0, 2, cc, g->u0, g->v0, g->u1, g->v1, false);
        }
        pen += g->adv * size / float(px);
    }
    return w;
}

std::string Gfx::ellipsize(Face f, float size, std::string_view s, float max_w) {
    if (measure(f, size, s) <= max_w) return std::string(s);
    float e = measure(f, size, "…"), w = 0;
    size_t i = 0;
    while (i < s.size()) {
        size_t n = i;
        next_codepoint(s, n);
        float cw = measure(f, size, s.substr(i, n - i));
        if (w + cw + e > max_w) break;
        w += cw; i = n;
    }
    while (i && s[i - 1] == ' ') i--;
    return std::string(s.substr(0, i)) + "…";
}

void Gfx::text_in(Face f, float size, Rect r, std::string_view s, Color c, Align a) {
    float x = a == Align::Left ? r.x : a == Align::Center ? r.cx() : r.r();
    text(f, size, x, r.cy() + size * .355f, ellipsize(f, size, s, r.w), c, a);
}

std::vector<std::string> Gfx::wrap(Face f, float size, std::string_view s, float max_w, size_t max_lines) {
    std::vector<std::string> out;
    std::string line;
    size_t i = 0;
    while (i < s.size() && out.size() < max_lines) {
        size_t e = s.find_first_of(" \n", i);
        auto word = std::string(s.substr(i, e == s.npos ? s.npos : e - i));
        auto cand = line.empty() ? word : line + " " + word;
        if (!line.empty() && measure(f, size, cand) > max_w) {
            if (out.size() + 1 == max_lines) { out.push_back(ellipsize(f, size, line + " " + std::string(s.substr(i)), max_w)); return out; }
            out.push_back(line); line = word;
        } else line = cand;
        if (e == s.npos) break;
        if (s[e] == '\n') { out.push_back(line); line.clear(); }
        i = e + 1;
    }
    if (!line.empty() && out.size() < max_lines) out.push_back(ellipsize(f, size, line, max_w));
    return out;
}

void Gfx::icon(uint32_t cp, float cx, float cy, float size, Color c) {
    int px = std::max(1, int(std::lround(size * scale_)));
    const auto *g = glyph(Face::Icons, px, cp);
    if (!g->drawable) return;
    float inv = 1 / scale_, w = float(g->w) * inv, h = float(g->h) * inv;
    auto snap = [&](float v, float o) { return std::round((v + o) * scale_) * inv - o; };
    // Lucide glyphs sit in a square em box; centre the box, not the ink.
    const auto &font = fonts_[size_t(Face::Icons)];
    int asc, desc, gap;
    stbtt_GetFontVMetrics(font.info, &asc, &desc, &gap);
    float s = stbtt_ScaleForMappingEmToPixels(font.info, size);
    float x = cx - g->adv * inv / 2 + float(g->ox) * inv, y = cy + float(asc + desc) * s / 2 + float(g->oy) * inv;
    Rect r{snap(x, ox_), snap(y, oy_), w, h};
    const Color cc[] = {c, c, c, c};
    quad(r, r, 0, 0, 2, cc, g->u0, g->v0, g->u1, g->v1, false);
}

void Gfx::apply_clip() {
    if (clips_.empty()) { glDisable(GL_SCISSOR_TEST); return; }
    auto r = clips_.back();
    glEnable(GL_SCISSOR_TEST);
    int x0 = int(std::floor(r.x * scale_)), y0 = int(std::floor(r.y * scale_)), x1 = int(std::ceil(r.r() * scale_)), y1 = int(std::ceil(r.b() * scale_));
    glScissor(vx_ + x0, vy_ + vh_ - y1, std::max(0, x1 - x0), std::max(0, y1 - y0));
}
void Gfx::push_clip(Rect r) {
    flush();
    r.x += ox_; r.y += oy_;
    if (!clips_.empty()) { auto &c = clips_.back(); float x = std::max(c.x, r.x), y = std::max(c.y, r.y); r = {x, y, std::max(0.f, std::min(c.r(), r.r()) - x), std::max(0.f, std::min(c.b(), r.b()) - y)}; }
    clips_.push_back(r); apply_clip();
}
void Gfx::pop_clip() { flush(); clips_.pop_back(); apply_clip(); }

Texture Gfx::upload(const uint8_t *rgba, int w, int h, bool mip) {
    Texture t{0, w, h};
    glGenTextures(1, &t.id);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (mip) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (auto p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
    return t;
}
void Gfx::destroy(Texture &t) { if (t.id) { if (cur_tex_ == t.id) { flush(); cur_tex_ = 0; } glDeleteTextures(1, &t.id); } t = {}; }

void Gfx::background(double time, float strength, Color ac) {
    flush();
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    glBindVertexArray(empty_vao_);
    if (make_target(bg_, 960, 540)) {
        glBindFramebuffer(GL_FRAMEBUFFER, bg_.fbo);
        glViewport(0, 0, bg_.w, bg_.h);
        glUseProgram(bg_prog_);
        glUniform4f(u_bg_, float(std::fmod(time, 5235.98)), strength, 0, 0);
        glUniform4f(u_bg2_, ac.r, ac.g, ac.b, 1);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(vx_, vy_, vw_, vh_);
    glEnable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, bg_.tex);
    glUseProgram(blit_prog_);
    glUniform2f(u_blit_, opacity_, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    apply_clip();
}

void Gfx::capture_blur() {
    flush();
    glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND);
    // Read back through a texture copy: the window surface cannot be sampled.
    if (!copy_.tex || copy_.w != vw_ || copy_.h != vh_) {
        if (copy_.tex) glDeleteTextures(1, &copy_.tex);
        glGenTextures(1, &copy_.tex);
        glBindTexture(GL_TEXTURE_2D, copy_.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vw_, vh_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (auto p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
        copy_.w = vw_; copy_.h = vh_;
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, copy_.tex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vx_, vy_, vw_, vh_);
    glGenerateMipmap(GL_TEXTURE_2D);
    if (make_target(blur_a_, 480, 270) && make_target(blur_b_, 480, 270)) {
        glBindVertexArray(empty_vao_);
        glUseProgram(blur_prog_);
        glViewport(0, 0, 480, 270);
        uint32_t src = copy_.tex;
        for (int i = 0; i < 8; i++) {
            auto &dst = i & 1 ? blur_b_ : blur_a_;
            glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
            glBindTexture(GL_TEXTURE_2D, src);
            float k = 1 + float(i / 2) * .8f;
            glUniform2f(u_blur_, i & 1 ? 0 : k / 480, i & 1 ? k / 270 : 0);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            src = dst.tex;
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(vx_, vy_, vw_, vh_);
    glEnable(GL_BLEND);
    cur_tex_ = 0;
    apply_clip();
}

void Gfx::draw_blur(float a) {
    flush();
    if (!blur_b_.tex) return;
    glBindVertexArray(empty_vao_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, blur_b_.tex);
    glUseProgram(blit_prog_);
    glUniform2f(u_blit_, a, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

bool Gfx::read_pixels(std::vector<uint8_t> &rgb, int &w, int &h) {
    flush();
    w = vw_; h = vh_;
    std::vector<uint8_t> px(size_t(w) * size_t(h) * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(vx_, vy_, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    if (glGetError() != GL_NO_ERROR) return false;
    rgb.resize(size_t(w) * size_t(h) * 3);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++)
        rgb[size_t((y * w + x) * 3 + c)] = px[size_t(((h - 1 - y) * w + x) * 4 + c)];
    return true;
}

}
