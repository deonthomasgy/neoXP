// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// USER can draw an XP visual style without loading a Windows theme service.
// These are views into persistent data owned by the native host. Other
// frontends leave the table empty, retaining their original USER behaviour.
namespace XpLuna {
// The installed NormalColor / NormalSize renderer and its preview use
// the same palette and non-client metrics even with Classic selected.
inline constexpr unsigned colors[] = {
    0xd4d0c8,0x004e98,0x0054e3,0x7a96df,0xffffff,
    0xffffff,0x000000,0x000000,0x000000,0xffffff,
    0xd4d0c8,0xd4d0c8,0x808080,0x316ac5,0xffffff,
    0xece9d8,0xaca899,0xaca899,0x000000,0xd8e4f8,
    0xffffff,0x716f64,0xf1efe2,0x000000,0xffffe1,
    0xb5b5b5,0x000080,0x3d95ff,0x9db9eb,0x316ac5,0xece9d8
};
inline constexpr unsigned border = 1, scroll = 17, caption_width = 23, caption_height = 25,
                          small_caption = 17, menu = 19;
struct Font { const char *face; int points; unsigned weight; };
inline constexpr Font fonts[] = {
    {"Trebuchet MS",10,700}, {"Tahoma",8,700}, {"Tahoma",8,400},
    {"Tahoma",8,400}, {"Tahoma",8,400}, {"Tahoma",8,400}
};
enum Part {
    Caption, Maximized, SmallCaption, Left, Right, Bottom, CaptionButton, CloseButton,
    Close, Minimize, Maximize, Restore, Help, Button, Check, Radio, Tab, Pane,
    Start, Flag, Taskbar, Tray, TaskButton,
    UserPane, More, MoreArrow, MoreArrowHot, Programs, ProgramSeparator,
    Places, PlaceSeparator, Logoff, LogoffButtons, LogoffButtonsHot, Tile, Count
};

struct Image {
    const unsigned char *bits = nullptr, *palette = nullptr;
    int width = 0, height = 0, depth = 0, pitch = 0, states = 0;
    unsigned colors = 0, key = 0xff00ff;
    int left = 0, right = 0, top = 0, bottom = 0;

    static unsigned Read(const unsigned char *p)
    {
        return p[0] | p[1] << 8 | p[2] << 16 | unsigned(p[3]) << 24;
    }

    // Uncompressed RT_BITMAP. Height is per state, with the strip in
    // display order even for a bottom-up DIB. Reject truncated data before
    // drawing, including partial rows and incomplete palettes.
    bool Open(const unsigned char *p, unsigned size, unsigned frames,
              int l = 0, int r = 0, int t = 0, int b = 0)
    {
        *this = {};
        if (!p || size < 40 || Read(p) != 40 || Read(p+16) || !frames) return false;
        const unsigned w = Read(p+4), h = Read(p+8), rows = h < 0x80000000u ? h : 0u-h;
        const unsigned format = Read(p+12), d = format >> 16;
        if ((format & 0xffff) != 1 || (d != 4 && d != 8 && d != 24 && d != 32) ||
            !w || w > 4096 || !rows || rows > 8192 || rows % frames) return false;
        const unsigned n = d > 8 ? 0 : (Read(p+32) ? Read(p+32) : 1u << d);
        if ((d <= 8 && n > (1u << d)) || (d > 8 && Read(p+32))) return false;
        const unsigned stride = ((w*d + 31)/32)*4, start = 40+4*n;
        if (start > size || rows > (size-start)/stride) return false;
        width = int(w); height = int(rows/frames); states = int(frames);
        depth = int(d); colors = n; palette = p+40;
        pitch = h == rows ? -int(stride) : int(stride);
        bits = p + start + (pitch < 0 ? (rows-1)*stride : 0);
        if (l >= 0 && r >= 0 && l < width && r < width-l) { left = l; right = r; }
        if (t >= 0 && b >= 0 && t < height && b < height-t) { top = t; bottom = b; }
        return true;
    }

    // Stretch just the middle of a strip. For tiny controls split the
    // available space between the fixed ends without reversing the centre.
    static int Axis(int x, int size, int original, int a, int b)
    {
        if (size == original) return x;
        if (size < a+b) {
            int split = (size*a)/(a+b);
            return x < split ? x : original-(size-x);
        }
        if (x < a) return x;
        if (x >= size-b) return original-(size-x);
        return a + (x-a)*(original-a-b)/(size-a-b);
    }

    // Return straight-alpha ARGB. The older indexed and 24-bit parts use
    // magenta as their transparent colour.
    unsigned Pixel(int x, int y, int w, int h, int state) const
    {
        x = Axis(x,w,width,left,right);
        y = Axis(y,h,height,top,bottom) + state*height;
        const auto *row = bits + pitch*y;
        unsigned rgb;
        if (depth == 32) return Read(row+4*x);
        if (depth == 24) {
            const auto *p = row+3*x;
            rgb = p[0] | p[1] << 8 | p[2] << 16;
        } else {
            const unsigned index = depth == 8 ? row[x] : (row[x/2] >> (x&1 ? 0 : 4)) & 15;
            if (index >= colors) return 0;
            rgb = Read(palette+4*index) & 0xffffff;
        }
        return rgb == key ? 0 : 0xff000000u | rgb;
    }
};
inline Image parts[Count];
inline bool enabled = false;
inline bool start_panel = false;
// Button rectangles come from the real shell toolbar.
// Keep its painted extent so the rebar background can show through the rest.
struct TaskBand {
    unsigned window = 0;
    int right = 0;
    unsigned active_dc = 0;
    int x = 0, y = 0, width = 0, height = 0;
    unsigned paint_dc = 0, item_window = 0, buffer_dc = 0;
    int item_left = 0;
    void Erase(unsigned hwnd, int left, int end)
    {
        if (hwnd != window) *this = {hwnd,0};
        active_dc = paint_dc = 0;
        if (left < right && end >= right) right = left > 0 ? left : 0;
    }
    void Button(unsigned hwnd, int end)
    {
        if (hwnd != window) *this = {hwnd,0};
        if (end > right) right = end;
    }
    void Prepare(unsigned hwnd, unsigned dc, int left, unsigned target, bool buffered = false)
    {
        if (hwnd != window) *this = {hwnd,0};
        paint_dc = dc; item_left = left; item_window = target;
        buffer_dc = buffered ? dc : 0;
    }
    unsigned Edge(unsigned hwnd, unsigned dc, int left, int top, int end, int bottom, bool active)
    {
        Button(hwnd,end);
        // The pressed toolbar button has no ETO_OPAQUE operation. Instead
        // comctl follows DrawEdge with a dithered fill inside its two-pixel border.
        active_dc = active ? dc : 0;
        x = left + 2; y = top + 2;
        width = end - left - 4; height = bottom - top - 4;
        const unsigned target = paint_dc && paint_dc == dc && item_left == left ? item_window : 0;
        paint_dc = 0;
        return target;
    }
    bool ClassicFill(unsigned hwnd, unsigned dc, int left, int top, int w, int h)
    {
        if (!active_dc || hwnd != window || dc != active_dc) return false;
        active_dc = 0;
        return x == left && y == top && width == w && height == h;
    }
};
inline TaskBand tasks;
}
