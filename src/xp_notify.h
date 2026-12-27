// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstring>

// The 32-bit XP shell's notification-area protocol. Applications using the
// native provider still send their requests to Explorer's installed tray.
namespace XpNotify {
template<class Ch> struct Icon {
    unsigned size, window, id, flags, callback, icon;
    Ch tip[128];
    unsigned state, mask;
    Ch info[256];
    unsigned timeout;
    Ch title[64];
    unsigned infoFlags;
    unsigned char guid[16];
};
struct Packet {
    unsigned signature = 0x34753423, operation = 0;
    Icon<unsigned short> data = {};
};
static_assert(sizeof(Icon<unsigned char>) == 504 && sizeof(Packet) == 960);

template<class Ch, class Read, class Wide>
bool Encode(Packet &packet, unsigned operation, unsigned size, Read read, Wide wide)
{
    using Data = Icon<Ch>;
    constexpr auto v1 = offsetof(Data,tip)+64*sizeof(Ch);
    constexpr auto v2 = offsetof(Data,guid);
    if (operation > 4 || (size != v1 && size != v2 && size != sizeof(Data))) return false;
    Data input = {};
    if (!read(&input,size) || input.size != size) return false;
    packet = {};
    packet.operation = operation;
    auto &out = packet.data;
    out.size = sizeof out;
    out.window = input.window;
    out.id = input.id;
    out.flags = input.flags & (size == v1 ? 7u : size == v2 ? 31u : 63u);
    if (out.flags & 1) out.callback = input.callback;
    if (out.flags & 2) out.icon = input.icon;
    auto text = [&](auto &dst, const auto &src, unsigned count) {
        for (unsigned i=0; i+1<count && src[i]; ++i)
            dst[i] = sizeof(Ch) == 2 ? src[i] : wide(src[i]);
    };
    if (out.flags & 4) text(out.tip,input.tip,size == v1 ? 64 : 128);
    if (out.flags & 8) { out.state = input.state; out.mask = input.mask; }
    if (out.flags & 16) {
        text(out.info,input.info,256);
        text(out.title,input.title,64);
        out.infoFlags = input.infoFlags;
    }
    if ((out.flags & 16) || operation == 4) out.timeout = input.timeout; // uVersion for NIM_SETVERSION
    if (out.flags & 32) std::memcpy(out.guid,input.guid,sizeof out.guid);
    return true;
}
}
