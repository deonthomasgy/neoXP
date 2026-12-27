// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "xp_display.h"

namespace XpShell {
// GUIDs have three little-endian numeric fields, then eight bytes in
// string order. Serialize each byte explicitly for the x86 guest layout.
inline constexpr unsigned ByteOrder[] = {3,2,1,0,5,4,7,6,8,9,10,11,12,13,14,15};
inline constexpr bool Separator(unsigned i) { return i == 4 || i == 6 || i == 8 || i == 10; }

inline constexpr bool Parse(const char16_t (&text)[39], unsigned (&id)[4])
{
    if (text[0] != '{' || text[37] != '}' || text[38]) return false;
    unsigned words[4] = {};
    for (unsigned i = 0, j = 1; i < 16; ++i) {
        if (Separator(i) && text[j++] != '-') return false;
        unsigned byte = 0;
        for (unsigned k = 0; k < 2; ++k) {
            const unsigned c = text[j++];
            if (c >= '0' && c <= '9') byte = byte * 16 + c - '0';
            else if ((c | 32) >= 'a' && (c | 32) <= 'f') byte = byte * 16 + (c | 32) - 'a' + 10;
            else return false;
        }
        const unsigned n = ByteOrder[i];
        words[n / 4] |= byte << (n % 4 * 8);
    }
    for (unsigned i = 0; i < 4; ++i) id[i] = words[i];
    return true;
}

// The host's registry stores strings as bytes. A REG_SZ can omit its
// terminator. Never read beyond the supplied default value of a CLSID key.
inline bool ParseClassValue(const unsigned char *data, unsigned size, unsigned (&id)[4])
{
    if (!data || (size != 38 && size != 39)) return false;
    char16_t text[39] = {};
    for (unsigned i = 0; i < size; ++i) text[i] = data[i];
    return Parse(text,id);
}

inline constexpr void Format(const unsigned (&id)[4], char16_t (&text)[39])
{
    constexpr char hex[] = "0123456789ABCDEF";
    text[0] = '{';
    for (unsigned i = 0, j = 1; i < 16; ++i) {
        if (Separator(i)) text[j++] = '-';
        const unsigned n = ByteOrder[i], byte = id[n / 4] >> (n % 4 * 8);
        text[j++] = hex[(byte >> 4) & 15];
        text[j++] = hex[byte & 15];
    }
    text[37] = '}';
    text[38] = 0;
}

struct Class {
    unsigned id[4] = {};
    const char *path;
    constexpr Class(const char16_t (&clsid)[39], const char *server) : path(server)
    {
        if (!Parse(clsid, id)) path = nullptr;
    }
};

inline constexpr char Shell[] = "C:\\WINDOWS\\system32\\shell32.dll";
inline constexpr char Browser[] = "C:\\WINDOWS\\system32\\browseui.dll";
inline constexpr char Web[] = "C:\\WINDOWS\\system32\\shdocvw.dll";
inline constexpr char Urlmon[] = "C:\\WINDOWS\\system32\\urlmon.dll";

inline constexpr Class Link(u"{00021401-0000-0000-c000-000000000046}", Shell);
inline constexpr Class ImageExtractor(u"{3f30c968-480a-4c6c-862d-efc0897bb84b}", XpDisplay::viewer);
inline constexpr Class Computer(u"{20d04fe0-3aea-1069-a2d8-08002b30309d}", Shell);
inline constexpr Class Documents(u"{450d8fba-ad25-11d0-98a8-0800361b1103}", Shell);
inline constexpr Class Network(u"{208d2c60-3aea-1069-a2d7-08002b30309d}", Shell);
inline constexpr Class RecycleBin(u"{645ff040-5081-101b-9f08-00aa002f954e}", Shell);

// Address only the local, in-process providers needed by XP Explorer.
// Unsupported classes remain unregistered on the standalone desktop.
inline constexpr Class Installed[] = {
    {u"{3f4eef80-bfe8-11d0-a3a5-00c04fd706ec}", Browser}, // Image List Cache
    {u"{72eb61e0-8672-4303-9175-f2e4c68b2e7c}", Shell}, // Namespace Walker
    ImageExtractor,
    {u"{66e4e4fb-f385-4dd0-8d74-a2efd1bc6178}", XpDisplay::viewer}, // Image data factory
    {u"{ecd4fc4d-521c-11d0-b792-00a0c90312e1}", Browser}, // Shell Rebar BandSite
    {u"{af604efe-8897-11d1-b944-00a0c90312e1}", Browser}, // Microsoft Common Browser Architecture
    {u"{603d3801-bd81-11d0-a3a5-00c04fd706ec}", Browser}, // Shared Task Scheduler
    {u"{75048700-ef1f-11d0-9888-006097deacf9}", Shell}, // ActiveDesktop
    {u"{a5e46e3a-8849-11d1-9d8c-00c04fc99d61}", Web}, // Microsoft Browser Architecture
    {u"{42aedc87-2188-41fd-b9a3-0c966feabec1}", Web}, // MruPidlList
    {u"{603d3800-bd81-11d0-a3a5-00c04fd706ec}", Browser}, // Background Task Scheduler
    {u"{4622ad11-ff23-11d0-8d34-00a0c90f2719}", Shell}, // Classic Start Menu
    {u"{3f6953f0-5359-47fc-bd99-9f2cb95a62fd}", Shell}, // Personal Start Menu
    {u"{5b4dae26-b807-11d0-9815-00c04fd91972}", Shell}, // Menu Band
    Link,
    {u"{53bd6b4e-3780-4693-afc3-7161c2f3ee9c}", Web}, // MruLongList
    {u"{26fdc864-be88-46e7-9235-032d8ea5162e}", Shell}, // Merged Folder
    {u"{4657278a-411b-11d2-839a-00c04fd918d0}", Shell}, // Shell Drag and Drop helper
    {u"{ecd4fc4f-521c-11d0-b792-00a0c90312e1}", Shell}, // Menu Desk Bar
    {u"{ecd4fc4e-521c-11d0-b792-00a0c90312e1}", Browser}, // Shell Band Site Menu
    {u"{e13ef4e4-d2f2-11d0-9816-00c04fd91972}", Shell}, // Menu Site
    {u"{21EC2020-3AEA-1069-A2DD-08002B30309D}", Shell}, // Control Panel
    {u"{2227A280-3AEA-1069-A2DE-08002B30309D}", Shell}, // Printers and Faxes
    Computer,
    Documents,
    Network,
    RecycleBin,
    {u"{d969a300-e7ff-11d0-a93b-00a0c90f2719}", Shell}, // New menu
    {u"{d912f8cf-0396-4915-884e-fb425d32943b}", Shell}, // Property Helper Object
    {u"{6d5313c0-8c62-11d1-b2cd-006097df8c11}", Shell}, // Folder Options property pages
    {u"{ef8ad2d1-ae36-11d1-b2d2-006097df8c11}", Browser}, // Global Folder Settings
    {u"{af4f6510-f982-11d0-8595-00aa004cd6d8}", Browser}, // Registry Tree Options Utility
    {u"{7b8a2d94-0ac9-11d1-896c-00c04fb6bfc4}", Urlmon}, // Internet Security Manager
    {u"{7b8a2d95-0ac9-11d1-896c-00c04fb6bfc4}", Urlmon}, // Internet Zone Manager
    {u"{4a7ded0a-ad25-11d0-98a8-0800361b1103}", "C:\\WINDOWS\\system32\\mydocs.dll"},
    {u"{01e04581-4eee-11d0-bfe9-00aa005b4383}", Browser}, // Address Bar
    {u"{43a8f463-4222-11d2-b641-006097df5bd4}", Web}, // Shell Name Space ListView
    {u"{efa24e61-b078-11d0-89e4-00c04fc9e26e}", Web}, // Favorites Band
    {u"{efa24e62-b078-11d0-89e4-00c04fc9e26e}", Web}, // History Band
    {u"{efa24e64-b078-11d0-89e4-00c04fc9e26e}", Web}, // Explorer Band
    {u"{8856f961-340a-11d0-a96b-00c04fd705a2}", Web}, // Browser control
};

inline constexpr const char *Server(const unsigned (&id)[4])
{
    for (const auto &cls : Installed)
        if (id[0] == cls.id[0] && id[1] == cls.id[1] && id[2] == cls.id[2] && id[3] == cls.id[3])
            return cls.path;
    return nullptr;
}

// The standalone desktop's LVITEM.lParam points to the namespace PIDL.
// Require a single 20-byte root item (type 0x1f), a full known CLSID
// and its terminator. Ignore the root item's icon ordering byte.
template<class Reader>
unsigned DesktopFolder(unsigned pidl, Reader read)
{
    unsigned item[5] = {};
    unsigned short next = 0;
    if (!pidl || pidl > ~0u - 21 || !read(pidl,item,sizeof item) ||
        (item[0] & 0xffffff) != 0x1f0014 || !read(pidl + 20,&next,2) || next) return 0;
    auto is = [&](const Class &cls) {
        for (unsigned i = 0; i < 4; ++i) if (item[i+1] != cls.id[i]) return false;
        return true;
    };
    if (is(Computer)) return 17; // CSIDL_DRIVES
    if (is(Documents)) return 5; // CSIDL_PERSONAL
    if (is(Network)) return 18; // CSIDL_NETWORK
    if (is(RecycleBin)) return 10; // CSIDL_BITBUCKET
    return 0;
}

// A file-system item on the desktop is a single relative PIDL. Keep
// directory, ordinary file and Unicode-name flags intact for SHELL32.
template<class Reader>
bool DesktopFile(unsigned pidl, Reader read)
{
    unsigned header = 0;
    unsigned short next = 0;
    if (!pidl || !read(pidl,&header,4)) return false;
    const unsigned size = header & 0xffff, type = (header >> 16) & 0x7f;
    return size >= 16 && size <= 4096 && (type & 0x70) == 0x30 &&
           ((type & 3) == 1 || (type & 3) == 2) && pidl <= ~0u - size - 1 &&
           read(pidl+size,&next,2) && !next;
}
}
