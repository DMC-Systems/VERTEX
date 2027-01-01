// VERTEX boot animation: a real-time OpenGL ES 3.0 renderer.
//
// Every frame is computed from the clock, so motion is as smooth as the
// display allows (60 fps on Switch) and never depends on pre-rendered video.
// The host owns window, context and buffer swap. No libnx, SDL, threads or
// exceptions. All calls must happen with the GL context current.
#pragma once

#include <cstdint>

namespace vertex::boot {

enum class Language { German, English };

class BootAnimation {
public:
    BootAnimation() = default;
    ~BootAnimation() = default;  // call shutdown() while the context is current
    BootAnimation(const BootAnimation&) = delete;
    BootAnimation& operator=(const BootAnimation&) = delete;

    // asset_dir holds logo_color.png, logo_data.png and text.png,
    // e.g. "romfs:/boot". On failure everything is released, error() says why.
    bool init(const char* asset_dir, Language language);

    // Draws one frame into the currently bound framebuffer at the
    // origin of the current glViewport. With nwindowSetCrop(win, 0, 0, w, h) on a
    // 1080p buffer that is glViewport(0, 1080 - h, w, h).
    //   time      monotonic seconds, any origin; long gaps (blocking loads)
    //             are absorbed so the animation never jumps
    //   progress  real start-up progress 0..1, see below
    // The animation shows the logo only. If the system is still loading when
    // it ends, a separate loading screen follows: status text and a bar that
    // shows nothing but `progress`. The moment the bar is full the end fade
    // starts. If everything is loaded by then, no bar appears at all.
    // During the end fade the output is blended over what is already in the
    // framebuffer: draw the next screen first once fading() is true.
    // Leaves program, VAO, buffers, textures and blending unbound/disabled and
    // rebinds the caller's framebuffer.
    void render(double time, float progress, int width, int height);

    // Go to the end fade now, e.g. on a warm start or a button press.
    void skip();

    static constexpr float kImpactTime = 2.62f;  // the lights strike the logo
    float time() const { return clock_; }  // seconds of animation shown so far
    bool intro_done() const;  // the logo animation has played
    bool loading() const { return loading_start_ >= 0.f && !fading(); }  // bar on screen
    bool fading() const { return outro_start_ >= 0.f; }
    bool finished() const;
    void shutdown();
    const char* error() const { return error_; }

private:
    struct Target { uint32_t fbo = 0, tex = 0; int w = 0, h = 0; };
    static constexpr int kLevels = 6;

    bool fail(const char* what);
    uint32_t load_texture(const char* dir, const char* name);
    uint32_t link(const char* vs, const char* fs);
    bool make_target(Target& t, int w, int h);
    void drop_targets();
    bool resize(int w, int h);
    void build_geometry();
    void fullscreen(const Target& dst);

    uint32_t p_strip_ = 0, p_logo_ = 0, p_spark_ = 0, p_ui_ = 0;
    uint32_t p_down_ = 0, p_up_ = 0, p_shafts_ = 0, p_final_ = 0;
    uint32_t vao_empty_ = 0, vao_strip_ = 0, vao_spark_ = 0;
    uint32_t vbo_strip_ = 0, vbo_spark_ = 0;
    uint32_t tex_color_ = 0, tex_data_ = 0, tex_text_ = 0;
    int ribbon_first_ = 0, ribbon_verts_ = 0, ribbons_ = 0;
    int comet_verts_ = 0, sparks_ = 0;
    Target scene_, mip_[kLevels], shafts_;
    bool float_targets_ = false;

    Language language_ = Language::German;
    double last_time_ = -1.0;
    float clock_ = 0.f, shown_progress_ = 0.f, outro_start_ = -1.f, loading_start_ = -1.f;
    const char* error_ = "";
};

}  // namespace vertex::boot
