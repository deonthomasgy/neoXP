// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Only the native compatibility desktop has both the XP applet and an
// IShellPropSheetExt wallpaper provider. Re-evaluate for each mounted drive.
namespace XpDisplay {
inline bool available = false;
inline constexpr char panel[] = "C:\\WINDOWS\\system32\\desk.cpl";
inline constexpr char theme[] = "C:\\WINDOWS\\system32\\themeui.dll";
inline constexpr char extension[] = "{41E300E0-78B6-11CE-849B-444553540000}";
inline constexpr const char *classes[] = {
    extension,                                  // PlusPack CPL extension
    "{4C892621-6757-4FE0-AD8C-A6301BE7FBA2}", // Settings
    "{B12AE898-D056-4378-A844-6D393FE37956}", // Theme pages
    "{ADB9F5A4-E73E-49B8-99B6-2FA317EF9DBC}", // Screen saver
};
}
