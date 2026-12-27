// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "user.h"
#include "xp_runtime.h"
#include <cstring>

namespace XpTasks {
// The host queues a quit request. The guest answers it on a USER thread
// where an application can run a modal save prompt before the host exits.
enum class Quit { Idle, Requested, Querying, Accepted };
inline Quit quit = Quit::Idle;
inline unsigned selection = 0;

inline bool ShellWindow(unsigned hwnd)
{
    char klass[64] = {};
    return hwnd && User::GetClassName(hwnd,klass,sizeof klass) &&
           (!strcmp(klass,"Progman") || !strcmp(klass,"Shell_TrayWnd") || !strcmp(klass,"WorkerW"));
}

inline bool Eligible(unsigned style, unsigned extended, unsigned owner, bool icons)
{
    constexpr unsigned visible = 0x10000000, child = 0x40000000, iconic = 0x20000000;
    constexpr unsigned app = 0x40000, tool = 0x80, noActivate = 0x08000000;
    return (style & (visible | child)) == visible && (icons || !(style & iconic)) &&
           !(extended & noActivate) && ((extended & app) || (!owner && !(extended & tool)));
}

// USER records the last active popup on the owner. During WM_INITDIALOG
// or a nested dialog that record may still refer to a disabled window.
inline unsigned Modal(unsigned owner)
{
    if (!User::IsWindow(owner) || User::IsEnabled(owner)) return 0;
    const auto popup = User::ActivationWindow(owner).popup;
    if (User::IsVisible(popup) && User::IsEnabled(popup)) return popup;
    unsigned windows[User::WindowCapacity], count = 0;
    if (!User::WindowSnapshot(0,windows,User::WindowCapacity,count)) return 0;
    for (unsigned i=0; i<count; ++i) {
        if (!User::IsVisible(windows[i]) || !User::IsEnabled(windows[i])) continue;
        unsigned parent = User::Owner(windows[i]);
        for (unsigned depth=0; parent && depth<count; ++depth) {
            if (parent == owner) return windows[i];
            parent = User::Owner(parent);
        }
    }
    return 0;
}

// The desktop and taskbar participate in foreground changes but do not
// occupy slots in Alt+Tab. Group a modal dialog with its disabled owner.
inline unsigned List(unsigned current, bool icons, unsigned (&windows)[User::WindowCapacity], unsigned &active)
{
    unsigned count = 0, tasks = 0;
    active = ~0u;
    if (!User::WindowSnapshot(0,windows,User::WindowCapacity,count)) return 0;
    for (unsigned i=0; i<count; ++i) {
        const unsigned hwnd = windows[i];
        const auto info = User::ActivationWindow(hwnd);
        if (!Eligible(info.style,info.extended,info.owner,icons) || ShellWindow(hwnd)) continue;
        const auto target = User::IsEnabled(hwnd) ? hwnd : Modal(hwnd);
        if (!target) continue;
        if (hwnd == current || target == current) active = tasks;
        windows[tasks++] = target;
    }
    return tasks;
}

inline unsigned Next(unsigned current, bool reverse, bool icons)
{
    unsigned windows[User::WindowCapacity], active = 0;
    const unsigned tasks = List(current,icons,windows,active);
    if (!tasks) return 0;
    if (active == ~0u) return windows[reverse ? tasks-1 : 0];
    return windows[(active+(reverse ? tasks-1 : 1))%tasks];
}
}
