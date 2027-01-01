// SPDX-License-Identifier: GPL-2.0-only
// Entry point of the VERTEX shell, a library applet started by the VERTEX
// system applet. The start-up sequence follows uLaunch's uMenu.
#include "../../src/app.hpp"
#include "system_switch.hpp"
#include <vertex/util.hpp>
#include <ul/menu/am/am_LibnxLibappletWrap.hpp>
#include <ul/menu/am/am_LibraryAppletUtils.hpp>
#include <ul/menu/smi/sf/sf_PrivateService.hpp>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <malloc.h>

namespace { constexpr char kRoot[] = "sdmc:/vertex", kRomfs[] = "sdmc:/vertex/bin/shell/romfs.bin"; }

extern "C" {

AppletType __nx_applet_type = AppletType_LibraryApplet;
TimeServiceType __nx_time_service_type = TimeServiceType_Menu;
u32 __nx_fs_num_sessions = 3;
size_t __nx_heap_size = 296ull << 20;

void __libnx_init_time();
void __nx_win_init();
void __nx_win_exit();

static void need(Result rc) { if (R_FAILED(rc)) diagAbortWithResult(rc); }

void __appInit() {
    need(smInitialize());
    need(fsInitialize());
    need(fsdevMountSdmc());
    need(timeInitialize());
    __libnx_init_time();
    ul::InitializeLogging("vertex-shell");
    need(setsysInitialize());
    need(setInitialize());
    SetSysFirmwareVersion fw;
    need(setsysGetFirmwareVersion(&fw));
    hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro) | BIT(31));
    need(appletInitialize());
    need(hidInitialize());
    need(accountInitialize(AccountServiceType_System));
    need(nsInitialize());
    need(psmInitialize());
    need(nifmInitialize(NifmServiceType_System));
    __nx_win_init();
}

void __appExit() {
    ul::menu::smi::sf::FinalizePrivateService();
    romfsExit();
    __nx_win_exit();
    nifmExit(); psmExit(); nsExit(); accountExit(); hidExit(); appletExit(); setExit(); setsysExit(); timeExit();
    fsdevUnmountAll(); fsExit(); smExit();
}

// Worker threads decode images and speak TLS; 128 KiB of stack is too tight.
int __real___syscall_thread_create(struct __pthread_t **t, void *(*f)(void *), void *arg, void *stack, size_t size);
int __wrap___syscall_thread_create(struct __pthread_t **t, void *(*f)(void *), void *arg, void *stack, size_t size) {
    return __real___syscall_thread_create(t, f, arg, stack, stack || size ? size : 512 * 1024);
}

// The standard library ends here after an exception nobody caught. Its own way
// out closes the window while another thread still draws, which hides the cause
// behind error 2345-0008. Write down what happened and stop on the spot instead.
void __wrap_abort() {
    static std::atomic_flag once = ATOMIC_FLAG_INIT;
    if (!once.test_and_set()) {
        static char b[512];
        const char *what = "abort";
        if (auto e = std::current_exception()) { try { std::rethrow_exception(e); } catch (const std::exception &x) { what = x.what(); } catch (...) { what = "unknown exception"; } }
        auto m = mallinfo();
        int n = snprintf(b, sizeof b, "%s\nVERTEX %s, heap %zu, taken %zu, in use %zu\n", what, VERTEX_VERSION, __nx_heap_size, size_t(m.arena), size_t(m.uordblks));
        if (FILE *f = fopen("sdmc:/vertex/state/shell_error.txt", "wb")) { fwrite(b, 1, size_t(n), f); fclose(f); }
    }
    diagAbortWithResult(MAKERESULT(349, 2));
}

}

namespace {

struct Egl {
    EGLDisplay d = EGL_NO_DISPLAY; EGLSurface s = EGL_NO_SURFACE; EGLContext c = EGL_NO_CONTEXT;
    bool init(NWindow *win) {
        nwindowSetDimensions(win, 1920, 1080);
        d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(d, nullptr, nullptr)) return false;
        eglBindAPI(EGL_OPENGL_ES_API);
        const EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
        const EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        EGLConfig cfg; EGLint n = 0;
        if (!eglChooseConfig(d, ca, &cfg, 1, &n) || !n) return false;
        s = eglCreateWindowSurface(d, cfg, win, nullptr);
        c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, xa);
        return eglMakeCurrent(d, s, s, c) && eglSwapInterval(d, 1);
    }
};

// Frame times of the boot animation and of the shell, for hardware tests.
struct FrameLog {
    std::vector<float> boot, shell;
    bool written = false;
    void add(float ms, bool in_boot) { auto &v = in_boot ? boot : shell; if (v.size() < 3600) v.push_back(ms); }
    void write(const std::string &dir) {
        written = true;
        if (FILE *f = fopen((dir + "/frametimes.txt").c_str(), "w")) {
            for (auto [n, v] : {std::pair{"boot", &boot}, {"shell", &shell}}) {
                float sum = 0, worst = 0; int slow = 0;
                for (float x : *v) { sum += x; worst = std::max(worst, x); slow += x > 17.5f; }
                fprintf(f, "%s: frames %zu, average %.2f ms, worst %.2f ms, over 17.5 ms: %d\n", n, v->size(), v->empty() ? 0.f : sum / float(v->size()), worst, slow);
            }
            fclose(f);
        }
    }
};

uint32_t map_buttons(u64 k) {
    using namespace vertex;
    uint32_t r = 0;
    auto m = [&](u64 a, uint32_t b) { if (k & a) r |= b; };
    m(HidNpadButton_A, kA); m(HidNpadButton_B, kB); m(HidNpadButton_X, kX); m(HidNpadButton_Y, kY);
    m(HidNpadButton_L | HidNpadButton_AnySL, kL); m(HidNpadButton_R | HidNpadButton_AnySR, kR); m(HidNpadButton_ZL, kZL); m(HidNpadButton_ZR, kZR);
    m(HidNpadButton_Plus, kPlus); m(HidNpadButton_Minus, kMinus);
    m(HidNpadButton_Up | HidNpadButton_StickLUp, kUp); m(HidNpadButton_Down | HidNpadButton_StickLDown, kDown);
    m(HidNpadButton_Left | HidNpadButton_StickLLeft, kLeft); m(HidNpadButton_Right | HidNpadButton_StickLRight, kRight);
    return r;
}

[[noreturn]] void fatal(const char *what) {
    vertex::write_file_atomic(std::string(kRoot) + "/state/shell_error.txt", what);
    diagAbortWithResult(MAKERESULT(349, 1));
}

}

int main() {
    using namespace vertex;
    auto mode = ul::smi::MenuStartMode::Invalid;
    static ul::smi::SystemStatus st;
    need(ul::menu::am::ReadStartMode(mode));
    need(ul::menu::am::ReadFromInputStorage(&st, sizeof st));
    if (R_FAILED(romfsMountFromFsdev(kRomfs, 0, "romfs"))) fatal("romfs.bin is missing or damaged");
    set_random_source([](void *p, size_t n) { randomGet(p, n); });
    SocketInitConfig sc = *socketGetDefaultInitConfig();
    sc.tcp_rx_buf_size = 0x20000; sc.tcp_rx_buf_max_size = 0x80000; sc.sb_efficiency = 4;
    socketInitialize(&sc);

    SwitchSystem sys(mode, st);
    sys.init();
    // Every system dialog above the shell must react to HOME as well.
    ul::menu::am::RegisterLibnxLibappletHomeButtonDetection();
    ul::menu::smi::sf::RegisterOnMessageDetect([&](const ul::smi::MenuMessageContext &m) { sys.on_message(m); });

    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeAny(&pad);
    hidInitializeTouchScreen();

    auto *win = nwindowGetDefault();
    Egl egl;
    Gfx gfx;
    if (!egl.init(win)) fatal("EGL");
    if (!gfx.init("romfs:")) fatal(gfx.error().c_str());
    gfx.set_fallback_font(sys.fallback_font());

    App app(sys, gfx, Paths{kRoot}, "romfs:");
    app.start();
    need(ul::menu::smi::sf::InitializePrivateService());

    FrameLog log;
    double freq = double(armGetSystemTickFreq()), last = 0, start = double(armGetSystemTick()) / freq;
    uint32_t prev = 0; float repeat = 0;
    while (appletMainLoop()) {
        double now = double(armGetSystemTick()) / freq;
        float dt = last > 0 ? float(now - last) : 0;
        if (last > 0) log.add(dt * 1000, app.screen() == Screen::Boot);
        last = now;
        padUpdate(&pad);
        Input in;
        in.held = map_buttons(padGetButtons(&pad));
        in.down = in.held & ~prev;
        constexpr uint32_t dirs = kUp | kDown | kLeft | kRight;
        if (in.held & dirs && !(in.down & dirs)) { repeat -= dt; if (repeat <= 0) { in.down |= in.held & dirs; repeat = .085f; } }
        else if (in.down & dirs) repeat = .38f;
        prev = in.held;
        float ry = float(padGetStickPos(&pad, 1).y) / 32767.f;
        in.scroll = std::abs(ry) > .2f ? -ry : 0;
        HidTouchScreenState ts{};
        if (hidGetTouchScreenStates(&ts, 1) && ts.count > 0) { in.touch = true; in.tx = float(ts.touches[0].x) * 1.5f; in.ty = float(ts.touches[0].y) * 1.5f; }

        bool docked = appletGetOperationMode() == AppletOperationMode_Console;
        int w = docked ? 1920 : 1280, h = docked ? 1080 : 720;
        nwindowSetCrop(win, 0, 0, w, h);
        bool go_on = app.frame(in, now, 0, 1080 - h, w, h);      // GL counts from the bottom, the crop from the top
        eglSwapBuffers(egl.d, egl.s);
        if (!log.written && now - start > 40) log.write(std::string(kRoot) + "/state");
        if (!go_on) {
            if (!log.written) log.write(std::string(kRoot) + "/state");
            // The last image stays until the system applet asks for the exit.
            while (appletMainLoop()) svcSleepThread(10'000'000);
            break;
        }
    }
    sys.cancel_network();
    app.stop();
    return 0;
}
