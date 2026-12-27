// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../src/pe32.h"
#include "../src/xp_luna.h"
#include "../src/xp_display.h"
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#endif
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>

// No style is copied into the app bundle. Read RT_BITMAP resources directly
// from this machine's installed XP files, without executing either PE.
namespace HostXpLuna {
using Bytes = std::vector<unsigned char>;

// Local support is restricted to the installed XP SP3 Luna resource that
// matches our NormalColor metrics and strips. No other file can opt in by
// sharing the same name. This does not verify arbitrary visual styles.
inline bool Supported(const Bytes &style)
{
#ifdef __APPLE__
    if (style.size() != XpDisplay::style_size) return false;
    constexpr unsigned char expected[] = {
        0xdd,0x8e,0x86,0xe5,0xa7,0xc1,0x9e,0xa9,0xfe,0x0e,0x34,0x99,0x2b,0xab,0xef,0xe5,
        0x92,0x05,0x5d,0x68,0xeb,0x86,0x59,0x76,0x3c,0x83,0x00,0x55,0x8c,0xa5,0xdc,0xb4
    };
    unsigned char result[CC_SHA256_DIGEST_LENGTH];
    static_assert(sizeof result == sizeof expected);
    return CC_SHA256(style.data(),CC_LONG(style.size()),result) && !std::memcmp(result,expected,sizeof result);
#else
    (void)style;
    return false;
#endif
}

inline bool OpenPart(const Pe32::Image &pe, const Bytes &bytes, XpLuna::Part id, const char *key,
                     int count, int left = 0, int right = 0, int top = 0, int bottom = 0)
{
    unsigned short name[80] = {};
    unsigned n = 0;
    for (const char *piece : {"BLUE_", key, "_BMP"})
        while (*piece) {
            if (n == sizeof name / sizeof *name) return false;
            name[n++] = static_cast<unsigned char>(*piece++);
        }
    Pe32::Image::ResourceEntry entry;
    if (!pe.FindResource({2}, {0, name, n}, ~0u, entry)) return false;
    const unsigned pos = pe.FileOffset(entry.data);
    if (pos >= bytes.size() || entry.size > bytes.size()-pos) return false;
    return XpLuna::parts[id].Open(bytes.data()+pos, entry.size, count, left, right, top, bottom);
}

template<class Read> bool Load(Read read)
{
    using namespace XpLuna;
    static Bytes style, explorer;
    XpDisplay::supported_style = nullptr;
    enabled = start_panel = false;
    tasks = {};
    for (auto &item : parts) item = {};
    if (const char *s = std::getenv("NEOXP_CLASSIC"); s && *s == '1') return false;
    Pe32::Image pe;
    if (!read(XpDisplay::style, style) ||
        !pe.Parse(style.data(), style.size())) return false;
    // NormalColor, NormalSize. Values describe the strips and fixed
    // margins in the Blue variant. An optional part may be missing.
    auto load = [&](Part id, const char *key, int count, int l=0, int r=0, int t=0, int b=0) {
        return OpenPart(pe, style, id, key, count, l, r, t, b);
    };
    if (!load(Caption,"FRAMECAPTION",2,28,35,9,17) ||
        !load(Left,"FRAMELEFT",2,2,2) || !load(Right,"FRAMERIGHT",2,2,2) ||
        !load(Bottom,"FRAMEBOTTOM",2,5,5,2,2) ||
        !load(CaptionButton,"CAPTIONBUTTON",8,5,5,5,5) ||
        !load(CloseButton,"CLOSEBUTTON",8,5,5,5,5) ||
        !load(Close,"CLOSEGLYPH",8) || !load(Minimize,"MINIMIZEGLYPH",8) ||
        !load(Maximize,"MAXIMIZEGLYPH",8) || !load(Restore,"RESTOREGLYPH",8) ||
        !load(Help,"HELPGLYPH",8) || !load(Start,"STARTBUTTON",3,6,52,13,14) ||
        !load(Taskbar,"TASKBARBACKGROUND",1,0,0,15,11) ||
        !load(Tray,"TASKBARTRAY",1,34,10,12,12)) return false;
    parts[Tray].key = 0xff0000;
    load(Maximized,"FRAMEMAXIMIZED",2,28,35,9,17);
    load(SmallCaption,"SMALLFRAMECAPTION",2,28,35,6,10);
    load(Button,"BUTTON",5,8,8,9,9);
    load(Check,"CHECKBOX13",12);
    load(Radio,"RADIOBUTTON13",8);
    load(Tab,"TABITEM",5,6,6,6,6);
    load(Pane,"TABPANEEDGE",1,2,4,2,4);
    load(TaskButton,"TASKBANDBUTTON",6,17,5,15,8);
    // XP Explorer's own StartPanel is made up of several child windows.
    // Give it the complete set of resources or retain its classic menu.
    const char *classic = std::getenv("NEOXP_CLASSIC_START");
    start_panel = !(classic && *classic == '1') &&
        load(UserPane,"STARTUSERPANEL",1,59,60,62,0) &&
        load(More,"STARTPANELMOREPROGBACKGROUND",1,3,0,0,1) &&
        load(MoreArrow,"STARTPANELMOREPROGARROW",1) &&
        load(MoreArrowHot,"STARTPANELMOREPROGARROWHOT",1) &&
        load(Programs,"STARTPANELMFUBACKGROUND",1,2,153,3,0) &&
        load(ProgramSeparator,"STARTPROGRAMSSEPARATOR",1) &&
        load(Places,"STARTPANELPLACESBACKGROUND",1,172,7,3,1) &&
        load(PlaceSeparator,"STARTPLACESSEPARATOR",1) &&
        load(Logoff,"STARTPANELLOGOFFBACKGROUND",1,49,47,0,38) &&
        load(LogoffButtons,"STARTPANELLOGOFFBUTTONS",1) &&
        load(LogoffButtonsHot,"STARTPANELLOGOFFBUTTONSHOT",1) &&
        load(Tile,"USERTILEBACKGROUND",1,6,10,6,10);
    Pe32::Image shell;
    if (read("C:\\WINDOWS\\explorer.exe", explorer) && shell.Parse(explorer.data(), explorer.size())) {
        unsigned size = 0;
        const auto *flag = shell.Resource(2, 143, &size);
        parts[Flag].Open(flag, size, 1);
    }
    enabled = true;
    if (Supported(style)) XpDisplay::supported_style = style.data();
    return true;
}
}
