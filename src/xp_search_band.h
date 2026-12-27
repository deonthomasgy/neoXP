// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "xp_luna_shell.h"

namespace XpSearchBand {
constexpr unsigned Layout = 0x8051, New = 0x8052, Customize = 0x8053;

// Keep the local search controls inside Explorer's search browser band.
// Its nested rebar holds New, Next and Customize. The outer band owns X.
inline unsigned Bar(unsigned host)
{
    const unsigned site = User::Parent(host), bar = User::Parent(site);
    const unsigned base = User::Parent(bar), frame = User::Parent(base);
    if (!XpLuna::Class(host,"Shell Embedding") || !XpLuna::Class(site,"OCHost") ||
        !XpLuna::Class(bar,"ReBarWindow32") || !XpLuna::Class(base,"BaseBar") ||
        (!XpLuna::Class(frame,"CabinetWClass") && !XpLuna::Class(frame,"ExploreWClass")) ||
        !User::FindWindowEx(bar,0,"ReBarWindow32",nullptr)) return 0;
    return bar;
}

inline unsigned Pane(unsigned host)
{
    return User::FindWindowEx(host,0,"#32770","Search");
}

inline bool Toolbar(unsigned bar, unsigned command, unsigned from)
{
    if ((command != 0 && command != 2) || !XpLuna::Class(from,"ToolbarWindow32") ||
        !XpLuna::Class(User::Parent(from),"ReBarWindow32") || User::Parent(User::Parent(from)) != bar)
        return false;
    const auto site = User::FindWindowEx(bar,0,"OCHost",nullptr);
    const auto host = site ? User::FindWindowEx(site,0,"Shell Embedding",nullptr) : 0;
    if (!host || Bar(host) != bar || !User::IsVisible(host)) return false;
    const auto pane = Pane(host);
    return pane && User::PostMessage(pane,command == 0 ? New : Customize,0,0);
}

// The outer cabinet runs its accelerators before DispatchMessage. Route
// dialog navigation to the modeless child before Enter opens a folder.
inline void Translate(User::Message &msg)
{
    if (msg.message != 0x100 || (msg.wparam != 9 && msg.wparam != 13 && msg.wparam != 27)) return;
    const unsigned child = msg.hwnd, pane = User::Parent(child), host = User::Parent(pane);
    if (!Bar(host) || pane != Pane(host) || !User::IsVisible(child)) return;
    msg.hwnd = pane;
    if (msg.wparam == 9) {
        msg.message = 0x28; // WM_NEXTDLGCTL
        msg.wparam = User::Modifiers() & 1;
        msg.lparam = 0;
    } else {
        msg.message = 0x111; // WM_COMMAND (IDCANCEL or default push button)
        msg.wparam = msg.wparam == 27 ? 2 : XpLuna::Class(child,"Button") &&
            (User::Style(child) & 15) <= 1 ? User::ControlID(child) : 1;
        msg.lparam = User::GetDlgItem(pane,msg.wparam);
    }
}
}
