// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "files.h"
#include <cstring>
#include <strings.h>
#include <vector>

namespace XpShortcut {
struct Shortcut { const char *link, *program; };
inline constexpr Shortcut Installed[] = {
    {"C:\\Documents and Settings\\All Users\\Start Menu\\Programs\\Accessories\\Calculator.lnk",
     "C:\\WINDOWS\\system32\\calc.exe"},
    {"C:\\Documents and Settings\\All Users\\Start Menu\\Programs\\Games\\Minesweeper.lnk",
     "C:\\WINDOWS\\system32\\winmine.exe"},
    {"C:\\Documents and Settings\\All Users\\Start Menu\\Programs\\Games\\Pinball.lnk",
     "C:\\Program Files\\Windows NT\\Pinball\\PINBALL.EXE"},
    {"C:\\Documents and Settings\\Administrator\\Start Menu\\Programs\\Accessories\\Notepad.lnk",
     "C:\\WINDOWS\\system32\\notepad.exe"},
};
inline constexpr unsigned Count = sizeof Installed / sizeof Installed[0];

// MS-SHLLINK sections 2.1-2.3. Accept the local LinkInfo layout used by
// the four installed XP shortcuts. Never interpret command arguments,
// network paths, relative paths or environment expansions as programs.
inline bool LocalTarget(const unsigned char *data, unsigned size, const char *target)
{
    static constexpr unsigned char clsid[16] = {1,20,2,0,0,0,0,0,192,0,0,0,0,0,0,70};
    auto word = [](const unsigned char *p) { return unsigned(p[0]) | unsigned(p[1]) << 8; };
    auto dword = [&](const unsigned char *p) { return word(p) | word(p+2) << 16; };
    if (!data || !target || size < 78 || dword(data) != 76 || memcmp(data+4,clsid,16)) return false;
    const unsigned flags = dword(data+20);
    if (!(flags & 2) || (flags & 0x120)) return false; // HasArguments or ForceNoLinkInfo
    const unsigned start = flags & 1 ? 78 + word(data+76) : 76;
    if (start > size || size-start < 28) return false;
    const auto *info = data + start;
    const unsigned length = dword(info), path = dword(info+16), suffix = dword(info+24);
    if (length > size-start || dword(info+4) != 28 || dword(info+8) != 1 ||
        path < 28 || path >= length || suffix < 28 || suffix >= length || info[suffix]) return false;
    const auto n = std::strlen(target);
    return n < length-path && !info[path+n] &&
           !strncasecmp(reinterpret_cast<const char *>(info+path),target,n);
}

inline const char *Resolve(Files::Session &files, const Shortcut &pin)
{
    unsigned node = 0, handle = 0, status = 0, size = 0, done = 0;
    if (files.store.Lookup(pin.program,node) || files.Open(pin.link,1,3,3,0,handle,status)) return nullptr;
    std::vector<unsigned char> bytes;
    if (!files.Size(handle,size) && size && size <= 65536) bytes.resize(size);
    const bool found = !bytes.empty() && !files.Read(handle,bytes.data(),size,done) && done == size;
    files.Close(handle);
    return found && LocalTarget(bytes.data(),size,pin.program) ? pin.program : nullptr;
}
}
