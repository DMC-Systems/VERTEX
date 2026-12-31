// VERTEX boot guard. SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <ul/ul_Result.hpp>

namespace ul::system::vertex {

    enum class PowerAction : u32 { None = 0, Sleep = 1, Reboot = 2, Shutdown = 3, StockHomeMenu = 4 };

    // Runs before anything else. Falls back to the stock HOME menu when the
    // recovery combo is held, when previous starts failed, or on sysMMC
    // without explicit opt-in. Atmosphere always applies the qlaunch override
    // on the first launch, so its own override_key cannot serve this purpose.
    void RunBootGuard();

    // Counts shell launches that never became healthy.
    void OnShellLaunch();
    void OnShellHealthy();

    // Requested from the shell, executed from the main loop after the reply.
    void RequestPowerAction(const u32 action);
    void ProcessPowerAction();

}
