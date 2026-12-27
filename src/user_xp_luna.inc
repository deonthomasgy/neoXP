// SPDX-License-Identifier: GPL-2.0-or-later
bool LunaHover(const Gdi::RECT &r)
{
    return mouse_x >= r.left && mouse_x < r.right && mouse_y >= r.top && mouse_y < r.bottom;
}

void LunaFrame(const Window &w, Gdi::POINT p, bool active)
{
    using namespace XpLuna;
    const int state = active ? 0 : 1;
    const Gdi::RECT bar = At(w.caption,p);
    const int x = p.x+w.width, y = p.y+w.height;
    const Part image = (w.extended&0x80) && parts[SmallCaption].bits ? SmallCaption :
                      (w.style&0x1000000) && parts[Maximized].bits ? Maximized : Caption;
    LunaPart(screen,image,{p.x,p.y,x,bar.bottom},state);
    const int height = bar.top-p.y;
    LunaPart(screen,Left,{p.x,bar.bottom,bar.left,y-height},state);
    LunaPart(screen,Right,{bar.right,bar.bottom,x,y-height},state);
    LunaPart(screen,Bottom,{p.x,y-height,x,y},state);
}

bool LunaCaptionButton(const Gdi::RECT &r, unsigned flags, bool active)
{
    using namespace XpLuna;
    static constexpr Part glyphs[] = {Close,Minimize,Maximize,Restore,Help};
    if ((flags&15) > 4) return false;
    const Part glyph = glyphs[flags&15];
    const int state = (active ? 0 : 4) + (flags&Win98Frame::Inactive ? 3 :
        flags&Win98Frame::Pushed ? 2 : LunaHover(r) ? 1 : 0);
    const int cx = (r.left+r.right)/2, cy = (r.top+r.bottom)/2;
    int side = r.right-r.left-1;
    if (side > r.bottom-r.top-1) side = r.bottom-r.top-1;
    if (side > 21) side = 21;
    if (side < 7) return false;
    const int x = cx-side/2, y = cy-side/2;
    const int n = side >= 17 ? 13 : 9;
    const int gx = cx-n/2, gy = cy-n/2;
    return LunaPart(screen, glyph == Close ? CloseButton : CaptionButton,
                    {x,y,x+side,y+side},state) &&
           LunaPart(screen,glyph,{gx,gy,gx+n,gy+n},state);
}

// Explorer owns layout, labels, clicks and the clock. Skin only the
// horizontal tray and its Start button. Never cover notification icons or
// the toolbar that Explorer uses for running programs.
void LunaTaskbar(HWND h, const Window &w)
{
    if (w.height > w.width || w.height < 18 || w.height > 100) return;
    const Window *start = Find(FindWindowEx(h,0,"Button",nullptr));
    const HWND notify = FindWindowEx(h,0,"TrayNotifyWnd",nullptr);
    const auto *tray = Find(notify);
    if (!start || !tray || start->width < 80 || !Shows(*start)) return;
    auto *visible = new RectList;
    const auto bar = WindowScreenRect(w);
    WindowVisible(h,bar,false,*visible,false);
    // Keep the guest's interactive toolbars. They paint independently in
    // the rebar and the notification area, including when a task is added.
    const HWND parents[] = {FindWindowEx(h,0,"ReBarWindow32",nullptr),notify};
    for (HWND parent : parents) {
        if (!parent) continue;
        for (HWND child=Find(parent)->first; child; ) {
            const auto *band = Find(child);
            if (!band) break;
            if (Shows(*band)) {
                if (Equal(band->class_name,"ToolbarWindow32") || Equal(band->class_name,"SysPager"))
                    visible->Subtract(WindowScreenRect(*band));
                const HWND toolbar = FindWindowEx(child,0,"ToolbarWindow32",nullptr);
                const auto *buttons = Find(toolbar);
                if (buttons && Shows(*buttons)) {
                    auto bounds = WindowScreenRect(*buttons);
                    if (Equal(band->class_name,"MSTaskSwWClass")) {
                        const auto &extent = XpLuna::tasks;
                        const int right = extent.window == toolbar ? extent.right : 0;
                        if (right < buttons->width) bounds.right = bounds.left + right;
                        if (extent.y >= 2 && extent.y < buttons->height)
                            bounds.top += extent.y - 2;
                    }
                    if (bounds.right > bounds.left) visible->Subtract(bounds);
                }
            }
            child = band->next;
        }
    }
    const int save = visible->n ? Gdi::SaveDC(screen) : 0;
    if (save && Gdi::IntersectClipRegion(screen,visible->r,visible->n)) {
        LunaPart(screen,XpLuna::Taskbar,bar);
        const auto r = WindowScreenRect(*start);
        const int state = start->pressed || start->check ? 2 : LunaHover(r) ? 1 : 0;
        const int x = r.left, cy = (r.top+r.bottom)/2;
        LunaPart(screen,XpLuna::Start,{x-2,bar.top,r.right,bar.bottom},state);
        const auto &flag = XpLuna::parts[XpLuna::Flag];
        const int flag_height = flag.height > 0 ? std::min(flag.height,bar.bottom-bar.top-4) : 0;
        const int flag_width = flag_height ? flag.width*flag_height/flag.height : 0;
        const int flag_top = cy-flag_height/2;
        const int content = x+9;
        LunaPart(screen,XpLuna::Flag,{content,flag_top,content+flag_width,flag_top+flag_height});
        Gdi::SetBkMode(screen,1);
        Gdi::SelectObject(screen,MetricFont(0x508));
        Gdi::SIZE size{};
        Gdi::GetTextExtentPoint32A(screen,"start",5,&size);
        const int label = content+flag_width+4;
        const int y = cy-size.cy/2;
        Gdi::SetTextColor(screen,Gdi::RGB(69,76,16));
        Gdi::TextOutA(screen,label+1,y+1,"start",5);
        Gdi::SetTextColor(screen,0xffffff);
        Gdi::TextOutA(screen,label,y,"start",5);
        const auto *clock = Find(FindWindowEx(notify,0,"TrayClockWClass",nullptr));
        const auto area = WindowScreenRect(*tray);
        LunaPart(screen,XpLuna::Tray,{area.left-8,bar.top,bar.right,bar.bottom});
        if (clock && Shows(*clock) && clock->title[0]) {
            const auto cell = WindowScreenRect(*clock);
            Gdi::SelectObject(screen,MetricFont(0x501));
            const unsigned n = Length(clock->title);
            Gdi::GetTextExtentPoint32A(screen,clock->title,n,&size);
            Gdi::TextOutA(screen,(cell.left+cell.right-size.cx)/2,(cell.top+cell.bottom-size.cy)/2,
                          clock->title,n);
        }
    }
    if (save) Gdi::RestoreDC(screen,save);
    delete visible;
}
