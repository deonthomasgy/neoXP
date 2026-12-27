// SPDX-License-Identifier: GPL-2.0-or-later
// XP Explorer asks SHELL32 for SSF_STARTPANELON before constructing
// DV2ControlHost. The 9x library handles its familiar shell settings,
// but predates the XP bit in the second SHELLSTATE flags word.
    API_CASE("SHGetSetSettings") {
        constexpr unsigned startPanel = 0x00200000;
        const unsigned proc = ModuleProcedure(FindModule("SHELL32.DLL"), nullptr, 68);
        if (proc) Call(proc, a, 3);
        if (a[0] && !a[2] && (a[1] & startPanel) && a[0] <= ~0u - 31) {
            unsigned flags = 0;
            if (Read(a[0] + 28, &flags, 4)) {
                flags = XpLuna::start_panel ? flags | 2u : flags & ~2u;
                Store(a[0] + 28, &flags, 4);
            }
        }
        return 0;
    }
