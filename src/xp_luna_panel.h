// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "xp_luna.h"

// STARTPANELPARTS and properties of XP's NormalColor, NormalSize style.
// These metrics are in logical pixels at the guest desktop's 96 dpi.
namespace XpLuna {
constexpr unsigned panel_handle = 0x40001;
struct PanelPart {
    Part image;
    int width, height;
    struct Margins { int left, right, top, bottom; } margins;
    Part hot = Count;
};
inline constexpr PanelPart panel[] = {
    {Count, 380,440, {}},
    {UserPane, 380,64, {}},
    {More, 190,30, {8,8,0,6}},
    {MoreArrow, 16,24, {}, MoreArrowHot},
    {Programs, 190,306, {6,4,9,5}},
    {ProgramSeparator, 172,2, {}},
    {Places, 190,336, {4,6,9,5}},
    {PlaceSeparator, 134,2, {}},
    {Logoff, 380,40, {0,0,4,2}},
    {LogoffButtons, 72,24, {}, LogoffButtonsHot},
    {Tile, 55,55, {8,6,8,6}}
};
inline const PanelPart *Lookup(unsigned handle, unsigned index)
{
    return start_panel && handle == panel_handle && index < sizeof panel/sizeof *panel ?
           &panel[index] : nullptr;
}
}
