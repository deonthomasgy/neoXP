// SPDX-License-Identifier: GPL-2.0-or-later
// This transient USER surface belongs to the foreground session. Paint on
// the published image so application DCs and the desktop never retain pixels
// from the chooser. Use each task's own icon and the current guest metrics.
void PaintXpTaskSwitcher()
{
    unsigned tasks[WindowCapacity], active = 0;
    const unsigned count = XpTasks::List(XpTasks::selection,true,tasks,active);
    if (active >= count || !published_dc) return;
    constexpr int columns = 7, rows = 3, page = columns*rows;
    constexpr int margin = 8, cell = 44, iconSize = 32;
    const unsigned first = (active/page)*page;
    const unsigned shown = count-first > page ? page : count-first;
    const int lines = (shown+columns-1)/columns;
    const int width = 2*margin+columns*cell;
    const int height = 2*margin+lines*cell+28;
    const int left = (published_width-width)/2, top = (published_height-height)/2;
    const auto dc = published_dc;
    const int save = Gdi::SaveDC(dc);
    if (!save) return;
    Gdi::ResetSurfaceDC(dc);
    const auto *colors = Win98Frame::SystemColors();
    Gdi::RECT outer = {left,top,left+width,top+height};
    Fill(dc,outer,colors[15]);
    Win98Draw::DrawEdge(dc,&outer,5,15);
    CaptionEnvironment painter;
    painter.dc = dc;
    painter.colors = colors;
    for (unsigned i=0; i<shown; ++i) {
        const int x = left+margin+int(i%columns)*cell;
        const int y = top+margin+int(i/columns)*cell;
        if (first+i == active) {
            Fill(dc,{x+1,y+1,x+cell-1,y+cell-1},colors[13]);
            Fill(dc,{x+4,y+4,x+cell-4,y+cell-4},colors[15]);
        }
        const HWND target = tasks[first+i];
        // A modal sheet keeps the icon of the task that owns it.
        const HWND owner = Owner(target);
        const HWND h = owner && !IsEnabled(owner) ? owner : target;
        const auto *w = Find(h);
        if (!w) continue;
        unsigned icon = w->icon_large;
        if (!icon) icon = ClassAccess(h,-14,0,2); // GCL_HICON
        if (!icon) icon = SystemMenuIcon(h,*w);
        painter.window = h;
        painter.ok = true;
        const int pos = (cell-iconSize)/2;
        if (icon && frame_icon && CallbackContext(frame_icon_context,h))
            painter.DrawIcon(dc,x+pos,y+pos,icon,iconSize,iconSize);
        else painter.ok = false;
        if (!painter.ok) painter.DrawDefaultIcon(x+pos,y+pos,iconSize,iconSize);
    }
    Gdi::RECT label = {left+margin,top+height-margin-24,left+width-margin,top+height-margin};
    Win98Draw::DrawEdge(dc,&label,10,15);
    if (const auto *w = Find(tasks[active])) {
        Gdi::SelectObject(dc,MetricFont(0x501));
        Gdi::SetBkMode(dc,Gdi::TRANSPARENT);
        Gdi::SetTextColor(dc,CaptionEnvironment::Native(colors[18]));
        painter.Ellipsis(dc,w->title,Length(w->title),
            {label.left,label.top,label.right-5,label.bottom},0,5);
    }
    Gdi::RestoreDC(dc,save);
}
