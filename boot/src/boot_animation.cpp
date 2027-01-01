#include "boot_animation.hpp"

#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_THREAD_LOCALS
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "logo_paths.inc"
#include "shaders.inc"

#ifndef GL_R11F_G11F_B10F
#define GL_R11F_G11F_B10F 0x8C3A
#endif

namespace vertex::boot {
namespace {

// Timeline in seconds.
constexpr float kCometStart = .25f, kCometEnd = 1.75f;
constexpr float kContourStart = 1.42f, kContourEnd = 2.45f;
constexpr float kFillStart = 1.95f, kFillEnd = 2.95f;
constexpr float kImpact = BootAnimation::kImpactTime;
constexpr float kRibbonStart = 2.45f, kRibbonEnd = 4.60f;
constexpr float kPushEnd = 3.75f;
constexpr float kIntroEnd = 4.20f;   // logo animation over, loading screen may follow
constexpr float kBarOpen = .55f;
constexpr float kOutro = .60f;
constexpr int kPathN = 193;

float sat(float x) { return std::clamp(x, 0.f, 1.f); }
float ramp(float t, float a, float b) { return sat((t - a) / (b - a)); }
float smooth(float x) { return x * x * x * (x * (x * 6.f - 15.f) + 10.f); }  // C2
float ease_out(float x) { return 1.f - std::pow(1.f - x, 3.f); }
float mix(float a, float b, float x) { return a + (b - a) * x; }
// Fast rise, exponential decay, continuous.
float hit(float t, float at, float rise, float decay) {
    if (t < at - rise) return 0.f;
    return t < at ? smooth((t - at + rise) / rise) : std::exp(-(t - at) / decay);
}
// Comet head: enters fast, glides out along the swoosh.
float comet_head(float t) {
    const float x = ramp(t, kCometStart, kCometEnd);
    return .17f + .85f * (1.f - std::pow(1.f - x, 2.f)) * (.82f + .18f * smooth(sat(x * 2.f)));
}

struct Rng {
    uint32_t s = 0x5EED1234u;
    float operator()() {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return float(s >> 8) / 16777216.f;
    }
    float range(float a, float b) { return a + (b - a) * (*this)(); }
};

struct StripVertex { float x, y, nx, ny, u, v, kind, width; };
struct Spark { float x, y, vx, vy, t0, life, size, seed; };

struct Ribbon { float p[4][2]; float width; };
// Cubic Beziers on the virtual 1280x720 screen, after the boot screen design.
// The luminous edge lies on the left-hand side of the travel direction.
constexpr Ribbon kRibbons[] = {
    {{{-190.f, 760.f}, {-60.f, 480.f}, {60.f, 330.f}, {330.f, 40.f}}, -125.f},
    {{{640.f, 840.f}, {900.f, 650.f}, {1080.f, 560.f}, {1420.f, 390.f}}, 125.f},
    {{{40.f, 420.f}, {190.f, 610.f}, {410.f, 735.f}, {830.f, 700.f}}, 60.f},
    {{{940.f, 250.f}, {1050.f, 150.f}, {1140.f, 70.f}, {1290.f, -100.f}}, 70.f},
    {{{1040.f, 330.f}, {1150.f, 250.f}, {1240.f, 160.f}, {1400.f, 60.f}}, 90.f},
};
constexpr float kRibbonLevel[] = {.80f, 1.05f, .62f, .60f, .30f};

GLint loc(GLuint p, const char* n) { return glGetUniformLocation(p, n); }

void bind_tex(int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

}  // namespace

bool BootAnimation::fail(const char* what) {
    shutdown();
    error_ = what;
    return false;
}

uint32_t BootAnimation::load_texture(const char* dir, const char* name) {
    char path[512];
    std::snprintf(path, sizeof path, "%s/%s", dir, name);
    int w = 0, h = 0, n = 0;
    const bool text = std::strcmp(name, "text.png") == 0;
    stbi_uc* px = stbi_load(path, &w, &h, &n, text ? 1 : 4);
    if (!px) return 0;
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, text ? GL_R8 : GL_RGBA8, w, h, 0, text ? GL_RED : GL_RGBA,
                 GL_UNSIGNED_BYTE, px);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    const bool mips = std::strcmp(name, "logo_data.png") != 0;
    if (mips) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(px);
    return tex;
}

uint32_t BootAnimation::link(const char* vs, const char* fs) {
    const GLuint prog = glCreateProgram();
    const char* src[2] = {vs, fs};
    for (int i = 0; i < 2; i++) {
        const GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        glShaderSource(s, 1, &src[i], nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof log, nullptr, log);
            std::fprintf(stderr, "[boot] shader: %s\n", log);
        }
        glAttachShader(prog, s);
        glDeleteShader(s);
    }
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok) return prog;
    glDeleteProgram(prog);
    return 0;
}

bool BootAnimation::make_target(Target& t, int w, int h) {
    t.w = std::max(w, 1);
    t.h = std::max(h, 1);
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    if (float_targets_)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, t.w, t.h, 0, GL_RGB, GL_FLOAT, nullptr);
    else
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB10_A2, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindTexture(GL_TEXTURE_2D, 0);
    return ok;
}

void BootAnimation::drop_targets() {
    auto drop = [](Target& t) {
        if (t.fbo) glDeleteFramebuffers(1, &t.fbo);
        if (t.tex) glDeleteTextures(1, &t.tex);
        t = Target{};
    };
    drop(scene_);
    drop(shafts_);
    for (Target& t : mip_) drop(t);
}

bool BootAnimation::resize(int w, int h) {
    if (scene_.w == w && scene_.h == h) return true;
    drop_targets();
    bool ok = make_target(scene_, w, h);
    for (int i = 0; i < kLevels; i++) ok = ok && make_target(mip_[i], w >> (i + 1), h >> (i + 1));
    return ok && make_target(shafts_, w / 4, h / 4);
}

void BootAnimation::build_geometry() {
    std::vector<StripVertex> v;
    // One triangle strip per comet; `across` rows of quads per ribbon.
    for (const auto& path : {kPathTop, kPathBottom}) {
        for (int i = 0; i < kPathN; i++) {
            const int a = std::max(i - 1, 0), b = std::min(i + 1, kPathN - 1);
            float tx = path[b][0] - path[a][0], ty = path[b][1] - path[a][1];
            const float l = std::sqrt(tx * tx + ty * ty);
            const float u = float(i) / (kPathN - 1);
            for (float s : {-1.f, 1.f})
                v.push_back({path[i][0], path[i][1], -ty / l, tx / l, u, s, 0.f, 210.f});
        }
    }
    comet_verts_ = kPathN * 2;
    ribbon_first_ = int(v.size());
    ribbons_ = int(std::size(kRibbons));
    constexpr int kSeg = 128;
    for (int r = 0; r < ribbons_; r++) {
        const auto& R = kRibbons[r];
        for (int i = 0; i <= kSeg; i++) {
            const float t = float(i) / kSeg, m = 1.f - t;
            float p[2], d[2];
            for (int k = 0; k < 2; k++) {
                p[k] = m*m*m*R.p[0][k] + 3*m*m*t*R.p[1][k] + 3*m*t*t*R.p[2][k] + t*t*t*R.p[3][k];
                d[k] = m*m*(R.p[1][k]-R.p[0][k]) + 2*m*t*(R.p[2][k]-R.p[1][k]) + t*t*(R.p[3][k]-R.p[2][k]);
            }
            const float l = std::sqrt(d[0]*d[0] + d[1]*d[1]);
            for (float s : {-1.f, 1.f})
                v.push_back({p[0], p[1], -d[1]/l, d[0]/l, t, s, float(r + 1), R.width});
        }
    }
    ribbon_verts_ = (kSeg + 1) * 2;

    glGenVertexArrays(1, &vao_empty_);
    glGenVertexArrays(1, &vao_strip_);
    glGenBuffers(1, &vbo_strip_);
    glBindVertexArray(vao_strip_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_strip_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(StripVertex)), v.data(), GL_STATIC_DRAW);
    auto attribs = [](int divisor) {
        for (GLuint i = 0; i < 2; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void*>(size_t(i) * 16));
            glVertexAttribDivisor(i, GLuint(divisor));
        }
    };
    attribs(0);

    Rng rnd;
    std::vector<Spark> s;
    // Shed by the comets along their way.
    for (int i = 0; i < 260; i++) {
        const float t0 = rnd.range(kCometStart + .15f, kCometEnd);
        const float h = sat(comet_head(t0)) * (kPathN - 2);
        const int k = int(h);
        const auto& path = i & 1 ? kPathTop : kPathBottom;
        const float dx = path[k + 1][0] - path[k][0], dy = path[k + 1][1] - path[k][1];
        const float l = std::sqrt(dx * dx + dy * dy), sp = rnd.range(60.f, 620.f), side = rnd.range(-190.f, 190.f);
        s.push_back({path[k][0], path[k][1], dx / l * sp - dy / l * side, dy / l * sp + dx / l * side,
                     t0, rnd.range(.5f, 1.5f), rnd.range(.9f, 2.3f), rnd()});
    }
    // Burst from the lettering when the logo locks in.
    for (int i = 0; i < 170; i++) {
        const float x = rnd.range(120.f, 2060.f), up = rnd() < .5f ? -1.f : 1.f;
        s.push_back({x, up < 0 ? 275.f : 495.f, (x - 1086.f) * rnd.range(.15f, .75f), up * rnd.range(60.f, 560.f),
                     kImpact + rnd.range(-.04f, .10f), rnd.range(.6f, 1.9f), rnd.range(.8f, 2.1f), rnd()});
    }
    // Ambient dust, loops for as long as the system loads.
    for (int i = 0; i < 70; i++)
        s.push_back({rnd.range(-600.f, 2770.f), rnd.range(-450.f, 1500.f), rnd.range(-16.f, 16.f), rnd.range(-46.f, -12.f),
                     kImpact + rnd.range(0.f, 5.f), rnd.range(5.f, 9.f), rnd.range(.8f, 1.9f), 10.f + rnd()});
    sparks_ = int(s.size());
    glGenVertexArrays(1, &vao_spark_);
    glGenBuffers(1, &vbo_spark_);
    glBindVertexArray(vao_spark_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_spark_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(s.size() * sizeof(Spark)), s.data(), GL_STATIC_DRAW);
    attribs(1);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

bool BootAnimation::init(const char* asset_dir, Language language) {
    shutdown();
    language_ = language;
    error_ = "";
    glActiveTexture(GL_TEXTURE0);

    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++) {
        const char* e = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, GLuint(i)));
        if (e && std::strcmp(e, "GL_EXT_color_buffer_float") == 0) float_targets_ = true;
    }
    tex_color_ = load_texture(asset_dir, "logo_color.png");
    tex_data_ = load_texture(asset_dir, "logo_data.png");
    tex_text_ = load_texture(asset_dir, "text.png");
    if (!tex_color_ || !tex_data_ || !tex_text_) return fail("boot assets missing or unreadable");

    p_strip_ = link(kStripVS, kStripFS);
    p_logo_ = link(kLogoVS, kLogoFS);
    p_spark_ = link(kSparkVS, kSparkFS);
    p_ui_ = link(kUiVS, kUiFS);
    p_down_ = link(kFullVS, kDownFS);
    p_up_ = link(kFullVS, kUpFS);
    p_shafts_ = link(kFullVS, kShaftsFS);
    p_final_ = link(kFullVS, kFinalFS);
    for (GLuint p : {p_strip_, p_logo_, p_spark_, p_ui_, p_down_, p_up_, p_shafts_, p_final_})
        if (!p) return fail("boot shader failed to build");
    build_geometry();
    return true;
}

void BootAnimation::shutdown() {
    drop_targets();
    for (uint32_t* p : {&p_strip_, &p_logo_, &p_spark_, &p_ui_, &p_down_, &p_up_, &p_shafts_, &p_final_}) {
        if (*p) glDeleteProgram(*p);
        *p = 0;
    }
    for (uint32_t* t : {&tex_color_, &tex_data_, &tex_text_}) {
        if (*t) glDeleteTextures(1, t);
        *t = 0;
    }
    for (uint32_t* a : {&vao_empty_, &vao_strip_, &vao_spark_}) {
        if (*a) glDeleteVertexArrays(1, a);
        *a = 0;
    }
    for (uint32_t* b : {&vbo_strip_, &vbo_spark_}) {
        if (*b) glDeleteBuffers(1, b);
        *b = 0;
    }
    float_targets_ = false;
    last_time_ = -1.0;
    clock_ = shown_progress_ = 0.f;
    outro_start_ = loading_start_ = -1.f;
}

bool BootAnimation::intro_done() const { return clock_ >= kIntroEnd; }
bool BootAnimation::finished() const { return fading() && clock_ - outro_start_ >= kOutro; }
void BootAnimation::skip() { if (!fading()) outro_start_ = clock_; }

void BootAnimation::render(double time, float progress, int width, int height) {
    if (!p_final_ || width <= 0 || height <= 0) return;

    // Clock: follows real time but swallows stalls longer than 1/20 s.
    float dt = last_time_ < 0 ? 0.f : float(std::clamp(time - last_time_, 0.0, .05));
    last_time_ = time;
    clock_ += dt;
    const float t = clock_;

    // The bar glides to the real value and never moves backwards.
    if (!fading() && loading_start_ < 0.f && intro_done()) {
        if (progress >= 1.f) outro_start_ = t;  // nothing left to wait for
        else loading_start_ = t;
    }
    if (loading_start_ >= 0.f) {
        const float goal = std::max(sat(progress), shown_progress_);
        shown_progress_ += (goal - shown_progress_) * (1.f - std::exp(-dt * (goal >= 1.f ? 13.f : 7.f)));
        if (goal >= 1.f && shown_progress_ > .996f) shown_progress_ = 1.f;
    }
    if (loading() && shown_progress_ >= 1.f) outro_start_ = t;
    const float out = fading() ? sat((t - outro_start_) / kOutro) : 0.f;

    GLint host_fbo = 0, host_vp[4] = {};
    glGetIntegerv(GL_VIEWPORT, host_vp);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &host_fbo);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlendEquation(GL_FUNC_ADD);
    for (GLuint i = 0; i < 3; i++) glBindSampler(i, 0);

    if (!resize(width, height)) {
        // Out of memory or unsupported format: never block the boot.
        drop_targets();
        glBindFramebuffer(GL_FRAMEBUFFER, GLuint(host_fbo));
        glViewport(host_vp[0], host_vp[1], width, height);
        if (!fading()) outro_start_ = t;
        clock_ = outro_start_ + kOutro;
        return;
    }

    // Camera: slow continuous push-out; the logo stays in the optical centre.
    const float push = 1.f + .13f * (1.f - ease_out(ramp(t, 0.f, kPushEnd)));
    const float leave = out * out * (3.f - 2.f * out);
    const float cy = 340.f;
    const float scale = .3734f * push * (1.f + .10f * leave);
    auto common = [&](GLuint p) {
        glUseProgram(p);
        glUniform4f(loc(p, "uLogo"), 640.f, cy, scale, 0.f);
        glUniform1f(loc(p, "uTime"), t);
    };

    const float impact = hit(t, kImpact, .22f, .34f);
    glBindFramebuffer(GL_FRAMEBUFFER, scene_.fbo);
    glViewport(0, 0, width, height);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);

    // 1. ribbons
    if (t > kRibbonStart) {
        common(p_strip_);
        glBindVertexArray(vao_strip_);
        for (int i = 0; i < ribbons_; i++) {
            const float late = float(i) * .13f;
            const float g = ease_out(ramp(t, kRibbonStart + late, kRibbonEnd - .5f + late));
            glUniform1f(loc(p_strip_, "uGrow"), g);
            glUniform1f(loc(p_strip_, "uBoost"), kRibbonLevel[i] * (1.f + .5f * leave));
            glDrawArrays(GL_TRIANGLE_STRIP, ribbon_first_ + i * ribbon_verts_, ribbon_verts_);
        }
    }

    // 2. logo; its own black outline separates it from the ribbons
    glBindVertexArray(vao_empty_);
    if (t > kCometStart) {
        common(p_logo_);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        bind_tex(0, tex_color_);
        bind_tex(1, tex_data_);
        glUniform1i(loc(p_logo_, "uColor"), 0);
        glUniform1i(loc(p_logo_, "uData"), 1);
        const float head = (comet_head(t) - .45f) / .55f;
        const float contour = mix(-160.f, 1500.f, smooth(ramp(t, kContourStart, kContourEnd)) * .6f +
                                                  ramp(t, kContourStart, kContourEnd) * .4f);
        const float fill = mix(-250.f, 3000.f, smooth(ramp(t, kFillStart, kFillEnd)) * .5f +
                                               ramp(t, kFillStart, kFillEnd) * .5f);
        const float accent = smooth(ramp(t, kImpact - .16f, kImpact)) * .72f + impact * .9f;
        // A reflection crosses the chrome every few seconds while loading.
        const float cycle = std::fmod(std::max(t - 4.1f, 0.f), 4.6f) / 1.7f;
        const float glint = t > 4.1f && cycle < 1.f ? mix(-500.f, 2900.f, smooth(cycle) * .4f + cycle * .6f) : -5000.f;
        const float heat = 1.f - smooth(ramp(t, kCometEnd - .3f, kCometEnd + .9f));
        glUniform4f(loc(p_logo_, "uAnim"), head * 1.06f - .045f, contour, fill, accent);
        glUniform4f(loc(p_logo_, "uAnim2"), 1.f - .94f * smooth(ramp(t, kFillStart + .4f, kFillEnd + .1f)), glint, heat, impact);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBlendFunc(GL_ONE, GL_ONE);
    }

    // 3. comets and sparks
    if (t < kCometEnd + .8f) {
        common(p_strip_);
        glBindVertexArray(vao_strip_);
        glUniform1f(loc(p_strip_, "uHead"), comet_head(t));
        glUniform1f(loc(p_strip_, "uComet"), smooth(ramp(t, kCometStart, kCometStart + .15f)) *
                                             (1.f - smooth(ramp(t, kCometEnd - .45f, kCometEnd + .7f))));
        glDrawArrays(GL_TRIANGLE_STRIP, 0, comet_verts_);
        glDrawArrays(GL_TRIANGLE_STRIP, comet_verts_, comet_verts_);
    }
    common(p_spark_);
    glBindVertexArray(vao_spark_);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, sparks_);

    // 4. loading screen, independent of the animation
    glBindVertexArray(vao_empty_);
    if (loading_start_ >= 0.f) {
        common(p_ui_);
        bind_tex(0, tex_text_);
        glUniform1i(loc(p_ui_, "uText"), 0);
        auto text = [&](int row, float y, float zoom, float reveal) {
            const float w = 682.667f * zoom, h = 42.667f * zoom;
            glUniform4f(loc(p_ui_, "uRect"), 640.f - w / 2, y - h / 2, w, h);
            glUniform4f(loc(p_ui_, "uUi"), 0.f, float(row), reveal, 0.f);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        };
        const float bar = ramp(t, loading_start_, loading_start_ + kBarOpen);
        if (bar > 0.f) {
            text(language_ == Language::German ? 0 : 1, 545.f, .84f, ease_out(bar));
            glUniform4f(loc(p_ui_, "uRect"), 640.f - 220.f, 591.f - 30.f, 440.f, 60.f);
            glUniform4f(loc(p_ui_, "uUi"), 1.f, 0.f, ease_out(bar), shown_progress_);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
    }
    glDisable(GL_BLEND);

    // 5. bloom: down the chain, then back up accumulating
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(p_down_);
    glUniform1i(loc(p_down_, "uTex"), 0);
    for (int i = 0; i < kLevels; i++) {
        const Target& src = i ? mip_[i - 1] : scene_;
        glBindTexture(GL_TEXTURE_2D, src.tex);
        glUniform2f(loc(p_down_, "uPx"), 1.f / float(src.w), 1.f / float(src.h));
        fullscreen(mip_[i]);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glUseProgram(p_up_);
    glUniform1i(loc(p_up_, "uTex"), 0);
    for (int i = kLevels - 1; i > 0; i--) {
        glBindTexture(GL_TEXTURE_2D, mip_[i].tex);
        glUniform2f(loc(p_up_, "uPx"), 1.f / float(mip_[i].w), 1.f / float(mip_[i].h));
        glUniform1f(loc(p_up_, "uGain"), .82f);
        fullscreen(mip_[i - 1]);
    }
    glDisable(GL_BLEND);

    // 6. light shafts, only around the impact
    const float shafts = hit(t, kImpact + .06f, .42f, .36f) * (1.f - ramp(t, 4.2f, 5.f));
    if (shafts > .002f) {
        glUseProgram(p_shafts_);
        glUniform1i(loc(p_shafts_, "uTex"), 0);
        glUniform2f(loc(p_shafts_, "uCenter"), .5f, 1.f - cy / 720.f);
        glUniform1f(loc(p_shafts_, "uLen"), .62f);
        glBindTexture(GL_TEXTURE_2D, mip_[1].tex);
        fullscreen(shafts_);
    }

    // 7. grade and hand over to the host framebuffer
    const float alpha = 1.f - smooth(sat(out * 1.15f - .15f));
    if (alpha < 1.f) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }
    glUseProgram(p_final_);
    bind_tex(0, scene_.tex);
    bind_tex(1, mip_[0].tex);
    bind_tex(2, shafts_.tex);
    glUniform1i(loc(p_final_, "uScene"), 0);
    glUniform1i(loc(p_final_, "uBloom"), 1);
    glUniform1i(loc(p_final_, "uShafts"), 2);
    glUniform2f(loc(p_final_, "uCenter"), .5f, 1.f - cy / 720.f);
    glUniform4f(loc(p_final_, "uFx"), .080f + .022f * impact, shafts > .002f ? shafts * .13f : 0.f,
                hit(t, kImpact, .16f, .16f) * .42f, smooth(ramp(t, kRibbonStart, kRibbonEnd)));
    const float ring = ramp(t, kImpact - .05f, kImpact + .95f);
    glUniform4f(loc(p_final_, "uOut"), alpha, std::fmod(t * 60.f, 256.f), .1f + 1.7f * ease_out(ring),
                ring > 0.f ? (1.f - ring) * (1.f - ring) * smooth(sat(ring * 8.f)) : 0.f);
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(host_fbo));
    glViewport(host_vp[0], host_vp[1], width, height);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glDisable(GL_BLEND);
    for (int i = 2; i >= 0; i--) bind_tex(i, 0);
    glUseProgram(0);
    glBindVertexArray(0);
}

void BootAnimation::fullscreen(const Target& dst) {
    glBindFramebuffer(GL_FRAMEBUFFER, dst.fbo);
    glViewport(0, 0, dst.w, dst.h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

}  // namespace vertex::boot
