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
// XP reparents the file list into its DirectUI host when common tasks
// are enabled. DefView still receives LVN notifications and owns the
// shell browser and drop target. Ignore unrelated lists in other panes.
inline unsigned ListDefView(unsigned list)
{
    if (!Class(list,"SysListView32")) return 0;
    unsigned parent = User::Parent(list);
    if (Class(parent,"CtrlNotifySink")) parent = User::Parent(parent);
    if (Class(parent,"DirectUIHWND")) parent = User::Parent(parent);
    if (Class(parent,"DUIViewWndClassName")) parent = User::Parent(parent);
    return Class(parent,"SHELLDLL_DefView") ? parent : 0;
}
// XP can focus a file list under a hidden notification sink while
// DirectUI shows the view. Only its live host can stand in for the sink.
inline bool VisibleHostedList(unsigned list, unsigned frame)
{
    const unsigned sink = User::Parent(list);
    if (!(User::Style(list) & 0x10000000) || !Class(sink,"CtrlNotifySink")) return false;
    const unsigned view = ListDefView(list), host = User::Parent(sink);
    return view && User::Parent(view) == frame && Class(host,"DirectUIHWND") &&
           User::IsVisible(host) && User::IsVisible(view);
}
// XP v6 paints a task button into a temporary compatible DC before
// blitting it to the toolbar. Keep the association local to Luna.
inline unsigned TaskWindow(unsigned dc)
{
    return dc && dc == tasks.buffer_dc ? tasks.window : User::WindowFromDC(dc);
}
inline bool Tasks(unsigned dc)
{
    if (!enabled) return false;
    const auto hwnd = TaskWindow(dc);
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
    const auto hwnd = TaskWindow(dc);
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
