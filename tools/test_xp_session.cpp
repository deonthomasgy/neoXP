// SPDX-License-Identifier: GPL-2.0-or-later
#include "xp_tasks.h"
#include "xp_notify.h"
#include "x86_xp_compat.h"
#include <cassert>
#include <cstring>

// A desktop with a shell, a document, a minimized app and a modal task.
// The modal task's stale popup entry exercises the owner-chain fallback.
namespace User {
bool WindowSnapshot(HWND, unsigned *out, unsigned capacity, unsigned &count)
{
    if (capacity < 7) return false;
    count = 7;
    for (unsigned i=0; i<count; ++i) out[i]=i+1;
    return true;
}
bool IsWindow(HWND h) { return h >= 1 && h <= 7; }
bool IsEnabled(HWND h) { return h != 5; }
bool IsVisible(HWND h) { return IsWindow(h); }
HWND Owner(HWND h) { return h == 4 ? 5 : 0; }
unsigned GetClassName(HWND h, char *out, unsigned capacity)
{
    const char *name = h == 1 ? "Shell_TrayWnd" : h == 6 ? "WorkerW" : h == 7 ? "Progman" : "App";
    const auto length = std::strlen(name);
    assert(length < capacity);
    std::memcpy(out,name,length+1);
    return length;
}
Win98Activation::Window ActivationWindow(HWND h)
{
    Win98Activation::Window w;
    w.style = 0x10000000 | (h == 3 ? 0x20000000 : 0);
    w.owner = Owner(h);
    return w;
}
}

int main()
{
    using XpTasks::Eligible;
    constexpr unsigned visible = 0x10000000, minimized = 0x20000000, child = 0x40000000;
    constexpr unsigned app = 0x40000, tool = 0x80, noActivate = 0x08000000;
    assert(Eligible(visible,0,0,false));
    assert(!Eligible(0,0,0,true) && !Eligible(visible|child,app,0,true));
    assert(!Eligible(visible|minimized,0,0,false) && Eligible(visible|minimized,0,0,true));
    assert(!Eligible(visible,tool,0,true) && !Eligible(visible,noActivate|app,0,true));
    assert(!Eligible(visible,0,1,true) && Eligible(visible,app,1,true));

    unsigned choices[User::WindowCapacity], active = 0;
    assert(XpTasks::List(5,true,choices,active) == 3 && active == 2);
    assert(choices[0] == 2 && choices[1] == 3 && choices[2] == 4);
    assert(XpTasks::Next(1,false,true) == 2 && XpTasks::Next(1,true,true) == 4);
    assert(XpTasks::Next(2,false,true) == 3 && XpTasks::Next(2,false,false) == 4);
    assert(XpTasks::Next(4,false,true) == 2 && XpTasks::Next(2,true,true) == 4);

    const char *cmd = R"(rundll32 C:\WINDOWS\system32\shell32.dll,Control_RunDLL timedate.cpl)";
    assert(XpCompat::PanelCommand(XpCompat::Rundll,cmd).empty());
    XpRuntime::standalone = true;
    assert(XpCompat::PanelCommand(XpCompat::Rundll,cmd) ==
           R"(rundll32 shell32.dll,Control_RunDLL C:\WINDOWS\system32\timedate.cpl)");
    assert(XpCompat::PanelCommand("other.exe",cmd).empty());
    assert(XpCompat::PanelCommand(XpCompat::Rundll,(std::string(cmd)+".bad").c_str()).empty());

    XpNotify::Packet packet;
    XpNotify::Icon<unsigned char> narrow = {};
    auto read = [&](void *out, unsigned n) {
        assert(n == narrow.size && n <= sizeof narrow);
        std::memcpy(out,&narrow,n);
        return true;
    };
    auto wide = [](unsigned ch) { return ch == 0x80 ? 0x20ac : ch; };
    // A V1 client only supplies 64 bytes of tooltip text.
    narrow.size = 88;
    narrow.window = 42;
    narrow.id = 2;
    narrow.flags = ~0u;
    narrow.callback = 0x8000;
    narrow.icon = 7;
    std::memset(narrow.tip,0x80,sizeof narrow.tip);
    assert(XpNotify::Encode<unsigned char>(packet,0,88,read,wide));
    const auto &out = packet.data;
    assert(packet.signature == 0x34753423 && packet.operation == 0 && out.size == 952);
    assert(out.window == 42 && out.id == 2 && out.flags == 7 && out.callback == 0x8000 && out.icon == 7);
    assert(out.tip[62] == 0x20ac && !out.tip[63] && !out.tip[64]);
    narrow.size = 488;
    narrow.flags = 8|16|32;
    narrow.state = narrow.mask = 1;
    narrow.info[0] = 'i';
    narrow.title[0] = 't';
    narrow.timeout = 9000;
    narrow.infoFlags = 1;
    assert(XpNotify::Encode<unsigned char>(packet,1,488,read,wide));
    assert(out.flags == 24 && out.state == 1 && out.mask == 1 && !out.tip[0]);
    assert(out.timeout == 9000 && out.info[0] == 'i' && out.title[0] == 't' && out.infoFlags == 1);
    narrow.size = sizeof narrow;
    narrow.guid[15] = 42;
    narrow.timeout = 3;
    assert(XpNotify::Encode<unsigned char>(packet,4,sizeof narrow,read,wide));
    assert(out.timeout == 3 && out.guid[15] == 42);
    assert(!XpNotify::Encode<unsigned char>(packet,5,sizeof narrow,read,wide));
    assert(!XpNotify::Encode<unsigned char>(packet,1,87,read,wide));
    assert(!XpNotify::Encode<unsigned char>(packet,1,~0u,read,wide));
    assert(!XpNotify::Encode<unsigned char>(packet,1,88,[](void *,unsigned){return false;},wide));

    auto utf16 = [](void *data,unsigned size) {
        auto &icon = *static_cast<XpNotify::Icon<unsigned short> *>(data);
        icon.size = size;
        icon.flags = 4;
        icon.tip[0] = 0x4e00;
        return true;
    };
    for (unsigned size : {152u,936u,952u}) {
        assert(XpNotify::Encode<unsigned short>(packet,2,size,utf16,wide));
        assert(out.tip[0] == 0x4e00 && !out.tip[1] && !out.guid[15]);
    }
}
