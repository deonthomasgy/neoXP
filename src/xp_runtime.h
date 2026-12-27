// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <vector>
namespace XpRuntime {
// Selected once by the native host for a marked XP-only profile.
inline bool standalone = false;
inline const char *ShellResource()
{
    return standalone ? "C:\\WINDOWS\\system32\\shell32.dll" : "C:\\WINDOWS\\SYSTEM\\SHELL32.DLL";
}
inline constexpr unsigned FileDialogToken = 0x71000012;
struct UserImage {
    unsigned type, id;
    std::vector<unsigned char> data;
};
inline std::vector<UserImage> images;
}
