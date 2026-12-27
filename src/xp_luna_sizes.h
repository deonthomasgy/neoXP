// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "xp_luna.h"
#include <cstring>
#include <strings.h>

namespace XpLuna {
// XP's installed blue Luna style has three system metric sets. Keep
// the preview selection separate from USER's active session metrics.
struct Size {
    const char *name;
    unsigned scroll, caption, small, menu;
    int points[6]; // caption, small caption, menu, status, message, icon
};
inline constexpr Size sizes[] = {
    {"NormalSize",scroll,caption_height,small_caption,menu,{10,8,8,8,8,8}},
    {"LargeFonts",19,29,19,21,{14,9,10,10,10,10}},
    {"ExtraLargeFonts",21,35,21,23,{17,10,12,10,12,12}}
};
inline constexpr unsigned size_count = sizeof sizes / sizeof *sizes;
inline unsigned active_size = 0;

// The native host may rasterize the installed XP faces once GDI knows
// the guest's display DPI. The reader returns malloc-owned guest bytes.
using ReadFont = bool (*)(const char *, unsigned char *&, unsigned &);
inline void (*install_fonts)(ReadFont) = nullptr;

inline unsigned SavedSize(const unsigned char *value, unsigned bytes)
{
    for (unsigned i=1; i<size_count; ++i)
        if (value && bytes == strlen(sizes[i].name)+1 && !value[bytes-1] &&
            !strcasecmp(reinterpret_cast<const char *>(value),sizes[i].name)) return i;
    return 0;
}
}
