// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "xp_luna_draw.h"
#include "user.h"
#include <string.h>

namespace XpLuna {
inline bool Class(unsigned window, const char *name)
{
    char label[64];
    return window && User::GetClassName(window,label,sizeof label) && !strcmp(name,label);
}
inline bool Tasks(unsigned dc)
{
    if (!enabled) return false;
    const auto hwnd = User::WindowFromDC(dc);
    return Class(hwnd,"ToolbarWindow32") && Class(User::Parent(hwnd),"MSTaskSwWClass");
}
inline bool DesktopLabel(unsigned dc)
{
    if (!enabled) return false;
    const auto hwnd = User::WindowFromDC(dc);
    if (!Class(hwnd,"SysListView32")) return false;
    const auto view = User::Parent(hwnd);
    return Class(view,"SHELLDLL_DefView") && Class(User::Parent(view),"Progman");
}
inline bool TaskBackground(unsigned dc, const Gdi::RECT &rect, bool erase)
{
    const auto hwnd = User::WindowFromDC(dc);
    const auto bar = User::Parent(User::Parent(User::Parent(hwnd)));
    Gdi::RECT full{};
    if (!Class(bar,"Shell_TrayWnd") || !User::GetWindowRect(bar,&full)) return false;
    Gdi::POINT at{full.left,full.top};
    if (!User::ScreenToClient(hwnd,&at)) return false;
    const int saved = Gdi::SaveDC(dc);
    if (!saved) return false;
    Gdi::IntersectClipRect(dc,rect.left,rect.top,rect.right,rect.bottom);
    Gdi::RECT bounds{};
    const bool visible = Gdi::GetClipBox(dc,&bounds) > 1;
    if (erase && visible) tasks.Erase(hwnd,bounds.left,bounds.right);
    // The taskbar strip is a vertical gradient. Draw only the affected
    // columns while preserving its vertical position in the parent.
    const bool drawn = visible && LunaPart(dc,Taskbar,{bounds.left,at.y,bounds.right,at.y+full.bottom-full.top});
    Gdi::RestoreDC(dc,saved);
    return drawn;
}
inline bool TaskEdge(unsigned dc, const Gdi::RECT &rect, bool pressed)
{
    if (!parts[TaskButton].bits || !Tasks(dc)) return false;
    // The button image has transparent margins. Its toolbar may have
    // erased them to COLOR_BTNFACE since the last taskbar paint.
    TaskBackground(dc,rect,false);
    return LunaPart(dc,TaskButton,rect,pressed ? 4 : 0);
}
}
