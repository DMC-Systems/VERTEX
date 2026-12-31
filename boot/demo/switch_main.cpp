// Standalone Switch test program: plays the boot animation on real hardware
// and records frame times to sdmc:/switch/vertex-boot-demo.txt.
//   A: end fade / replay    +: quit
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <switch.h>
#include <algorithm>
#include <cstdio>
#include <vector>
#include "../src/boot_animation.hpp"

int main() {
    romfsInit();
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    NWindow* win = nwindowGetDefault();
    nwindowSetDimensions(win, 1920, 1080);
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(dpy, nullptr, nullptr);
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                         EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    const EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    eglChooseConfig(dpy, ca, &cfg, 1, &n);
    EGLSurface surf = n ? eglCreateWindowSurface(dpy, cfg, win, nullptr) : EGL_NO_SURFACE;
    EGLContext ctx = n ? eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, xa) : EGL_NO_CONTEXT;
    vertex::boot::BootAnimation anim;
    std::vector<float> ms;
    const char* status = "ok";
    if (!n || !eglMakeCurrent(dpy, surf, surf, ctx)) {
        status = "EGL setup failed";
    } else {
        eglSwapInterval(dpy, 1);
        u64 lang = 0;
        SetLanguage id = SetLanguage_ENUS;
        setInitialize();
        if (R_SUCCEEDED(setGetSystemLanguage(&lang))) setMakeLanguage(lang, &id);
        setExit();
        const auto language = id == SetLanguage_DE ? vertex::boot::Language::German : vertex::boot::Language::English;
        bool ok = anim.init("romfs:/", language);
        if (!ok) status = anim.error();
        const double freq = double(armGetSystemTickFreq());
        double start = double(armGetSystemTick()) / freq, last = start;
        while (ok && appletMainLoop()) {
            padUpdate(&pad);
            const u64 down = padGetButtonsDown(&pad);
            if (down & HidNpadButton_Plus) break;
            const double now = double(armGetSystemTick()) / freq;
            if (down & HidNpadButton_A) {
                if (anim.finished()) { ok = anim.init("romfs:/", language); start = now; last = now; continue; }
                anim.skip();
            }
            const bool docked = appletGetOperationMode() == AppletOperationMode_Console;
            const int w = docked ? 1920 : 1280, h = docked ? 1080 : 720;
            nwindowSetCrop(win, 0, 0, w, h);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            glViewport(0, 1080 - h, w, h);  // GL counts from the bottom, the crop from the top
            const float p = float(std::min((now - start) / 7.0, 1.0));
            if (!anim.finished()) {
                anim.render(now, p, w, h);
                if (now > start + .1 && ms.size() < 4000) ms.push_back(float((now - last) * 1000.0));
            }
            last = now;
            eglSwapBuffers(dpy, surf);
        }
        anim.shutdown();
        eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    if (FILE* f = fopen("sdmc:/switch/vertex-boot-demo.txt", "w")) {
        float worst = 0, sum = 0;
        int slow = 0;
        for (float v : ms) { sum += v; worst = std::max(worst, v); slow += v > 17.5f; }
        fprintf(f, "status: %s\nframes: %zu\naverage ms: %.2f\nworst ms: %.2f\nframes over 17.5 ms: %d\n",
                status, ms.size(), ms.empty() ? 0.f : sum / float(ms.size()), worst, slow);
        fclose(f);
    }
    if (ctx) eglDestroyContext(dpy, ctx);
    if (surf) eglDestroySurface(dpy, surf);
    eglTerminate(dpy);
    romfsExit();
}
