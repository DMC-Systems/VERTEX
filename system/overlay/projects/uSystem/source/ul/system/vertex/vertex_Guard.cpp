// VERTEX boot guard. SPDX-License-Identifier: GPL-2.0-only
#include <ul/system/vertex/vertex_Guard.hpp>
#include <ul/os/os_System.hpp>
#include <sys/stat.h>
#include <cstdio>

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

        if(ReadFailCount() >= MaxFailedStarts) {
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
