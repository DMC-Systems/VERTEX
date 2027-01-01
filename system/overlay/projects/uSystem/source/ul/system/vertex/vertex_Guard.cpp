// VERTEX boot guard. SPDX-License-Identifier: GPL-2.0-only
#include <ul/system/vertex/vertex_Guard.hpp>
#include <ul/os/os_System.hpp>
#include <sys/stat.h>
#include <cstdio>
#include <cstring>

namespace ul::system::vertex {

    namespace {

        constexpr const char StateDirectory[] = "sdmc:/vertex/state";
        constexpr const char FailCountPath[] = "sdmc:/vertex/state/failed_starts";
        constexpr const char ReasonPath[] = "sdmc:/vertex/state/last_fallback.txt";
        constexpr const char AllowSysMmcPath[] = "sdmc:/vertex/config/allow_sysmmc";
        constexpr const char ExefsPath[] = "sdmc:/atmosphere/contents/0100000000001000/exefs.nsp";
        constexpr const char DisabledExefsPath[] = "sdmc:/atmosphere/contents/0100000000001000/exefs.nsp.vertex-off";

        constexpr u32 MaxFailedStarts = 3;
        constexpr u32 ComboPollCount = 30;
        constexpr u64 ComboPollIntervalNs = 20'000'000ul;
        constexpr u64 RecoveryCombo = HidNpadButton_L | HidNpadButton_Minus;

        PowerAction g_PendingAction = PowerAction::None;
        u32 g_PendingDelay = 0;

        bool Exists(const char *path) {
            struct stat st;
            return stat(path, &st) == 0;
        }

        u32 ReadFailCount() {
            u32 count = 0;
            if(auto f = fopen(FailCountPath, "r")) {
                if(fscanf(f, "%u", &count) != 1) {
                    count = 0;
                }
                fclose(f);
            }
            return count;
        }

        void WriteFailCount(const u32 count) {
            if(auto f = fopen(FailCountPath, "w")) {
                fprintf(f, "%u\n", count);
                fclose(f);
            }
        }

        // Renames our own exefs.nsp (replacing an older disabled copy). Returns when the
        // rename failed, so that we keep running instead of looping reboots.
        void FallBackToStock(const char *reason) {
            UL_LOG_WARN("[VERTEX] Falling back to the stock HOME menu: %s", reason);
            if(auto f = fopen(ReasonPath, "w")) {
                fprintf(f, "%s\n", reason);
                fclose(f);
            }
            remove(DisabledExefsPath);
            if(rename(ExefsPath, DisabledExefsPath) != 0) {
                UL_LOG_WARN("[VERTEX] Could not disable exefs.nsp, staying in VERTEX");
                return;
            }
            WriteFailCount(0);
            UL_RC_ASSERT(appletStartRebootSequence());
            while(true) {
                svcSleepThread(1'000'000'000ul);
            }
        }

        constexpr const char UpdateReadyPath[] = "sdmc:/vertex/update/ready";
        constexpr const char UpdateListPath[] = "sdmc:/vertex/update/list.txt";
        constexpr const char UpdateAppliedPath[] = "sdmc:/vertex/update/applied";
        constexpr const char UpdateUndonePath[] = "sdmc:/vertex/update/undone";

        void MakeParentDirectories(char *path) {
            for(auto p = path + sizeof("sdmc:/") - 1; *p; p++) {
                if(*p == '/') {
                    *p = '\0';
                    mkdir(path, 0777);
                    *p = '/';
                }
            }
        }

        // Calls fn(name) for every file of the update, in the order the shell wrote them.
        template<typename F>
        bool ForEachUpdateFile(F fn) {
            auto f = fopen(UpdateListPath, "r");
            if(!f) {
                return false;
            }
            static char line[512];
            bool ok = true;
            while(ok && fgets(line, sizeof(line), f)) {
                line[strcspn(line, "\r\n")] = '\0';
                if(line[0] && !strstr(line, "..")) {
                    ok = fn(line);
                }
            }
            fclose(f);
            return ok;
        }

        // The shell has unpacked and checked an update. Renames only, so a power loss at any
        // point is repaired by running this again. Replaced files are kept until the new
        // version has started.
        bool ApplyUpdate() {
            if(!Exists(UpdateReadyPath)) {
                return false;
            }
            static char from[600], to[600], old[600];
            bool replaced_self = false;
            const auto ok = ForEachUpdateFile([&](const char *name) {
                snprintf(from, sizeof(from), "sdmc:/vertex/update/files/%s", name);
                snprintf(to, sizeof(to), "sdmc:/%s", name);
                snprintf(old, sizeof(old), "sdmc:/vertex/update/old/%s", name);
                if(!Exists(from)) {
                    return true; // moved before an interruption
                }
                MakeParentDirectories(to);
                MakeParentDirectories(old);
                if(Exists(to)) {
                    remove(old);
                    if(rename(to, old) != 0) {
                        return false;
                    }
                }
                if(rename(from, to) != 0) {
                    rename(old, to);
                    return false;
                }
                replaced_self |= strcmp(to, ExefsPath) == 0;
                return true;
            });
            UL_LOG_INFO("[VERTEX] Update applied: %d", ok);
            if(ok) {
                if(auto f = fopen(UpdateAppliedPath, "w")) {
                    fclose(f);
                }
            }
            const auto marker_gone = remove(UpdateReadyPath) == 0;
            return ok && replaced_self && marker_gone;
        }

        // The new version never became healthy: put the previous files back.
        bool UndoUpdate() {
            if(!Exists(UpdateAppliedPath) || (remove(UpdateAppliedPath) != 0)) {
                return false;
            }
            static char to[600], old[600];
            bool any = false;
            ForEachUpdateFile([&](const char *name) {
                snprintf(to, sizeof(to), "sdmc:/%s", name);
                snprintf(old, sizeof(old), "sdmc:/vertex/update/old/%s", name);
                if(Exists(old)) {
                    remove(to);
                    any |= rename(old, to) == 0;
                }
                return true;
            });
            if(auto f = fopen(UpdateUndonePath, "w")) {
                fclose(f);
            }
            return any;
        }

        void RebootNow() {
            WriteFailCount(0);
            UL_RC_ASSERT(appletStartRebootSequence());
            while(true) {
                svcSleepThread(1'000'000'000ul);
            }
        }

        bool IsRecoveryComboHeld() {
            if(R_FAILED(hidInitialize())) {
                return false;
            }
            padConfigureInput(1, HidNpadStyleSet_NpadStandard);
            PadState pad;
            padInitializeDefault(&pad);

            bool held = false;
            for(u32 i = 0; (i < ComboPollCount) && !held; i++) {
                padUpdate(&pad);
                held = (padGetButtons(&pad) & RecoveryCombo) == RecoveryCombo;
                svcSleepThread(ComboPollIntervalNs);
            }
            hidExit();
            return held;
        }

    }

    void RunBootGuard() {
        mkdir("sdmc:/vertex", 0777);
        mkdir(StateDirectory, 0777);
        // uSystem and uLoader expect these to exist; uLaunch ships them in its package.
        for(const auto dir : {"sdmc:/vertex/system", "sdmc:/vertex/system/cache"}) {
            mkdir(dir, 0777);
        }

        if(ApplyUpdate()) {
            RebootNow(); // continue with the new system service
        }
        if(ReadFailCount() >= MaxFailedStarts) {
            if(UndoUpdate()) {
                UL_LOG_WARN("[VERTEX] The update did not start, going back to the previous version");
                RebootNow();
            }
            FallBackToStock("VERTEX did not reach a working state in 3 consecutive starts");
        }
        // Count the start itself: a crash before the shell launches must count too.
        WriteFailCount(ReadFailCount() + 1);

        if(IsRecoveryComboHeld()) {
            FallBackToStock("Recovery combo (L + Minus) was held during startup");
        }
        if(!ul::os::IsEmuMMC() && !Exists(AllowSysMmcPath)) {
            FallBackToStock("Started on sysMMC without /vertex/config/allow_sysmmc");
        }
    }

    namespace {
        bool g_FirstShellLaunch = true;
        bool g_ShellHealthySinceLaunch = false;
    }

    void OnShellLaunch() {
        // The first launch was already counted by RunBootGuard.
        if(!g_FirstShellLaunch && !g_ShellHealthySinceLaunch) {
            const auto count = ReadFailCount() + 1;
            WriteFailCount(count);
            if(count > MaxFailedStarts) {
                FallBackToStock("The shell crashed repeatedly before becoming responsive");
            }
        }
        g_FirstShellLaunch = false;
        g_ShellHealthySinceLaunch = false;
    }

    void OnShellHealthy() {
        if(!g_ShellHealthySinceLaunch) {
            g_ShellHealthySinceLaunch = true;
            if(ReadFailCount() != 0) {
                WriteFailCount(0);
            }
        }
    }

    void RequestPowerAction(const u32 action) {
        g_PendingAction = static_cast<PowerAction>(action);
        g_PendingDelay = 5; // main loop ticks, lets the SMI reply reach the shell first
    }

    void ProcessPowerAction() {
        if(g_PendingAction == PowerAction::None) {
            return;
        }
        if(g_PendingDelay > 0) {
            g_PendingDelay--;
            return;
        }
        const auto action = g_PendingAction;
        g_PendingAction = PowerAction::None;
        switch(action) {
            case PowerAction::Sleep:
                appletStartSleepSequence(true);
                break;
            case PowerAction::Reboot:
                UL_RC_ASSERT(appletStartRebootSequence());
                break;
            case PowerAction::Shutdown:
                UL_RC_ASSERT(appletStartShutdownSequence());
                break;
            case PowerAction::StockHomeMenu:
                FallBackToStock("Requested by the user in VERTEX");
                break;
            default:
                break;
        }
    }

}
