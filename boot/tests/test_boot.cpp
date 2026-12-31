// Headless checks: GL state contract, resolution change, stall handling, skip, progress gating.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <cstdio>
#include <cstdlib>
#include "../src/boot_animation.hpp"
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
using namespace vertex::boot;
static GLint geti(GLenum e) { GLint v = 0; glGetIntegerv(e, &v); return v; }
int main(int, char** argv) {
    auto get = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay d = get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    eglInitialize(d, nullptr, nullptr); eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ca[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE};
    CHECK(eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ca)));
    GLuint fbo, rb; glGenFramebuffers(1, &fbo); glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb); glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 480, 270);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    unsigned char p[4];
    BootAnimation a;
    CHECK(!a.init("/nonexistent", Language::German)); CHECK(a.error()[0]);
    CHECK(a.init(argv[1], Language::English));
    // Real progress below 1 keeps it idling, however long loading takes; size changes on the way.
    double t = 1000;
    for (int i = 0; i < 600; i++, t += 1 / 60.) {
        const bool small = i % 100 < 50; const int w = small ? 320 : 480, h = small ? 180 : 270;
        glViewport(0, 270 - h, w, h); glEnable(GL_SCISSOR_TEST); glEnable(GL_DEPTH_TEST);
        a.render(t, .5f, w, h);
        CHECK(glGetError() == 0); CHECK(geti(GL_DRAW_FRAMEBUFFER_BINDING) == GLint(fbo));
        CHECK(!geti(GL_CURRENT_PROGRAM) && !geti(GL_VERTEX_ARRAY_BINDING) && !geti(GL_TEXTURE_BINDING_2D) && !glIsEnabled(GL_BLEND));
        CHECK(geti(GL_VIEWPORT) == 0);
        if (!a.intro_done()) CHECK(!a.loading());
    }
    CHECK(a.intro_done() && a.loading() && !a.fading());
    for (int i = 0; i < 200 && !a.finished(); i++, t += 1 / 60.) { glViewport(0, 0, 480, 270); a.render(t, 1.f, 480, 270); }
    CHECK(a.finished());
    // End fade reveals what the host drew underneath.
    glClearColor(0, 1, 0, 1); glClear(GL_COLOR_BUFFER_BIT); a.render(t, 1.f, 480, 270);
    glReadPixels(5, 5, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p); CHECK(p[0] < 3 && p[1] > 252 && p[2] < 3);
    // Already loaded when the animation ends: straight into the system, no bar.
    CHECK(a.init(argv[1], Language::German));
    int frames = 0;
    for (t = 0; !a.finished() && frames < 400; frames++) { a.render(t += 1 / 60., 1.f, 320, 180); CHECK(!a.loading()); }
    CHECK(frames > 270 && frames < 300);
    // A ten second stall must not swallow the intro; skip ends it within .7 s.
    CHECK(a.init(argv[1], Language::German));
    a.render(0, 0, 480, 270); a.render(10, 1.f, 480, 270); CHECK(!a.intro_done() && !a.fading());
    a.skip(); int n = 0; for (t = 10; !a.finished() && n < 100; n++) a.render(t += 1 / 60., 1.f, 480, 270);
    CHECK(n <= 41); CHECK(glGetError() == 0);
    a.shutdown(); a.shutdown(); puts("all boot animation tests passed");
}
