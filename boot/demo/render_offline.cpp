// Renders the boot animation without a window (EGL surfaceless), using exactly
// the code that runs on the console. Writes raw RGB frames to stdout.
//   render_offline <assets> <w> <h> <fps> <seconds> [first-second] [en]
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "../src/boot_animation.hpp"

int main(int argc, char** argv) {
    if (argc < 6) return 2;
    const int w = atoi(argv[2]), h = atoi(argv[3]), fps = atoi(argv[4]);
    const double secs = atof(argv[5]), from = argc > 6 ? atof(argv[6]) : 0;
    auto get = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay d = get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (!eglInitialize(d, nullptr, nullptr)) return 3;
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ca[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE};
    EGLContext c = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ca);
    if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) return 4;
    GLuint fbo, rb;
    glGenFramebuffers(1, &fbo); glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);

    vertex::boot::BootAnimation a;
    using vertex::boot::Language;
    if (!a.init(argv[1], argc > 7 && !strcmp(argv[7], "en") ? Language::English : Language::German)) {
        fprintf(stderr, "init: %s\n", a.error()); return 5;
    }
    std::vector<unsigned char> px(size_t(w) * h * 4), row(size_t(w) * 3);
    const int n = int(secs * fps + .5), first = int(from * fps + .5);
    for (int i = 0; i < n; i++) {
        const double t = double(i) / fps;
        // Stand-in for real start-up progress: uneven steps, done at 7.2 s.
        float p = t < 5.2 ? .22f : t < 5.9 ? .47f : t < 6.6 ? .74f : t < 7.2 ? .90f : 1.f;
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, w, h);
        glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        if (!a.finished()) a.render(t, p, w, h);
        GLint now = 0; glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &now);
        if (GLenum e = glGetError(); e || GLuint(now) != fbo) { fprintf(stderr, "GL error %x frame %d\n", e, i); return 6; }
        if (i < first) continue;
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (int y = h - 1; y >= 0; y--) {
            for (int x = 0; x < w; x++) memcpy(&row[size_t(x) * 3], &px[(size_t(y) * w + x) * 4], 3);
            fwrite(row.data(), 1, row.size(), stdout);
        }
    }
    a.shutdown();
    fprintf(stderr, "finished=%d gl=%s\n", a.finished(), glGetString(GL_RENDERER));
}
