// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "dialog_template.h"
#include "xp_nt_version.h"
#include <stdio.h>
#include <string.h>

namespace XpAbout {
inline constexpr unsigned Procedure = 0x71000063, Dialog = 14352, Banner = 131,
                          BannerControl = 0x7ffe, IconControl = 12297, LicenseControl = 13586;

// The English XP SHELL32 template uses one bare anchor. Preserve the
// localized text and spacing when displaying it in a plain static control.
inline void LicenseLabel(char *text)
{
    char *start = strstr(text, "<A>");
    char *end = start ? strstr(start + 3, "</A>") : nullptr;
    if (!end) return;
    memmove(end, end + 4, strlen(end + 4) + 1);
    memmove(start, start + 3, strlen(start + 3) + 1);
}

// Bound the image size before GDI creates a bitmap from the optional
// banner. The XP shell stores it as a 413 x 72 indexed DIB.
inline bool ValidBanner(const unsigned char *dib, unsigned bytes)
{
    if (!dib || bytes < 40 || bytes > 65536) return false;
    unsigned header[3];
    memcpy(header, dib, sizeof header);
    return header[0] == 40 && header[1] == 413 && header[2] == 72;
}

// SHELL32 supplies the translated title and labels. Replace one literal
// placeholder only, never use a resource string as a printf format.
template <size_t N>
inline bool Substitute(char (&text)[N], const char *value)
{
    char *slot = strstr(text, "%s");
    if (!slot) return false;
    const size_t n = strlen(value);
    const char *tail = slot + 2;
    if (!n && *tail == ' ') ++tail;
    if (size_t(slot - text) + n + strlen(tail) >= N) return false;
    memmove(slot + n, tail, strlen(tail) + 1);
    memcpy(slot, value, n);
    return true;
}

// Keep the installed XP About dialog's supported controls. Omit the
// SysLink and registration rows before creating any windows. No registered
// owner, organization or product identifier is requested from the machine.
inline bool Prepare(DialogResource::Template &dialog, const char *name, unsigned pages)
{
    constexpr unsigned capacity = sizeof dialog.items / sizeof dialog.items[0];
    if (dialog.count > capacity || dialog.klass[0] || dialog.menu || dialog.menu_name[0] ||
        dialog.height < 160 || dialog.height > 512 || dialog.width < 200 || dialog.width > 512 ||
        !name || !name[0] || !Substitute(dialog.title, name)) return false;
    constexpr int gap = 54;
    unsigned kept = 0;
    bool app = false, version = false, ok = false;
    for (unsigned i = 0; i < dialog.count; ++i) {
        auto &item = dialog.items[i];
        if (item.class_id != (item.id == 1 ? 128u : 130u)) continue;
        switch (item.id) {
        case IconControl: break;
        case 13568: app = Substitute(item.title, name); break;
        case 13579: {
            const auto &v = XpNt::version;
            snprintf(item.title, sizeof item.title, "Version %u.%u (Build %u%s%s)",
                     v.major, v.minor, v.build, v.service_pack[0] ? ": " : "", v.service_pack);
            version = true;
            break;
        }
        case 13578: if (!Substitute(item.title, "")) continue; break;
        case 13095: item.y -= gap; break;
        case 13570: case 13571:
            if (!pages) continue;
            if (item.id == 13571) snprintf(item.title, sizeof item.title, "%u KB", pages * 4);
            item.y -= gap;
            break;
        case 1: ok = true; item.y -= gap; break;
        default: continue;
        }
        if (i != kept) dialog.items[kept] = item;
        ++kept;
    }
    if (!ok || !version || !app || kept >= capacity) return false;
    dialog.height -= gap;
    auto &banner = dialog.items[kept++];
    banner = {};
    banner.style = 0x5000000e; // STATIC, SS_BITMAP
    banner.id = BannerControl;
    banner.class_id = 130;
    banner.width = dialog.width;
    banner.height = 44;
    dialog.count = kept;
    return true;
}
}
