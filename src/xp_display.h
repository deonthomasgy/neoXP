// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Check the installed XP applet and the active profile's shell wallpaper
// provider independently for each mounted drive.
namespace XpDisplay {
inline bool available = false;
// Loaded Luna resources can be available while Classic is selected.
inline bool luna = false;
inline constexpr unsigned style_size = 4190352;
inline const unsigned char *supported_style = nullptr;
inline constexpr unsigned preview = 0x40002; // First Luna Blue preview handle, one per font size
inline constexpr char style[] = "C:\\WINDOWS\\Resources\\Themes\\Luna\\luna.msstyles";
inline constexpr char manager[] = "Software\\Microsoft\\Windows\\CurrentVersion\\ThemeManager";
inline constexpr char panel[] = "C:\\WINDOWS\\system32\\desk.cpl";
inline constexpr char theme[] = "C:\\WINDOWS\\system32\\themeui.dll";
inline constexpr char viewer[] = "C:\\WINDOWS\\system32\\shimgvw.dll";
inline constexpr char direct_ui[] = "C:\\WINDOWS\\system32\\duser.dll";
inline constexpr char drawing[] = "C:\\WINDOWS\\system32\\msimg32.dll";
inline constexpr char controls[] = "C:\\WINDOWS\\WinSxS\\x86_Microsoft.Windows.Common-Controls_6595b64144ccf1df_6.0.2600.5512_x-ww_35d4ce83\\comctl32.dll";
inline constexpr char imaging[] = "C:\\WINDOWS\\WinSxS\\x86_Microsoft.Windows.GdiPlus_6595b64144ccf1df_1.0.2600.5512_x-ww_dfb54e0c\\GdiPlus.dll";
inline constexpr char extension[] = "{41E300E0-78B6-11CE-849B-444553540000}";
inline constexpr const char *classes[] = {
    extension,                                  // PlusPack CPL extension
    "{4C892621-6757-4FE0-AD8C-A6301BE7FBA2}", // Settings
    "{B12AE898-D056-4378-A844-6D393FE37956}", // Theme pages
    "{ADB9F5A4-E73E-49B8-99B6-2FA317EF9DBC}", // Screen saver
};
}
