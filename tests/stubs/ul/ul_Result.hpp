// Just enough of libnx and uCommon to run the boot guard on a PC.
#pragma once
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t;
#define R_FAILED(x) ((x) != 0)
#define UL_RC_ASSERT(x) (void)(x)
#define UL_LOG_INFO(...) (void)0
#define UL_LOG_WARN(...) (void)0
struct Rebooted {};
enum { HidNpadButton_L = 1, HidNpadButton_Minus = 2, HidNpadStyleSet_NpadStandard = 0 };
struct PadState {};
extern std::string g_root; extern bool g_combo;
inline int hidInitialize() { return 0; }
inline void hidExit() {}
inline void padConfigureInput(int, int) {}
inline void padInitializeDefault(PadState *) {}
inline void padUpdate(PadState *) {}
inline u64 padGetButtons(PadState *) { return g_combo ? 3 : 0; }
inline void svcSleepThread(u64) {}
inline int appletStartRebootSequence() { throw Rebooted{}; }
inline int appletStartShutdownSequence() { return 0; }
inline int appletStartSleepSequence(bool) { return 0; }
// "sdmc:/x" lies below g_root.
inline std::string host(const char *p) { return g_root + (p + 5); }
inline FILE *sd_fopen(const char *p, const char *m) { return fopen(host(p).c_str(), m); }
inline int sd_stat(const char *p, struct stat *s) { return stat(host(p).c_str(), s); }
inline int sd_rename(const char *a, const char *b) { return rename(host(a).c_str(), host(b).c_str()); }
inline int sd_remove(const char *a) { return remove(host(a).c_str()); }
inline int sd_mkdir(const char *a, int m) { return mkdir(host(a).c_str(), m); }
