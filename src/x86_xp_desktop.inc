// SPDX-License-Identifier: GPL-2.0-or-later
// Only Explorer's standalone desktop list reaches this handler. XP's
// drag image helper expects an OLE drop service. Local placement uses
// the real list's selection, icon positions and hit test instead.
    API_CASE("XPDesktopDrag") {
        unsigned nm[11] = {};
        if (!virtual_memory.Access(a[3],sizeof nm,false) || !Read(a[3],nm,sizeof nm)) return 1;
        const unsigned list = nm[0], source = nm[3];
        if (source == ~0u || nm[8] > 32767 || nm[9] > 32767 ||
            User::WindowThread(list) != ThreadId() ||
            User::WindowProcess(list) != process_id) return 1;
        const bool right = int(nm[2]) == -111;
        const unsigned button = right ? 2 : 1, up = right ? 0x205 : 0x202;
        if (!(Api("GetKeyState",&button) & 0x8000)) return 1;
        const auto deadline = Now() + 30 * 1000000ull;
        Api("SetCapture",&list);
        bool dropped = false;
        Gdi::POINT point{};
        while (state != Failed && state != Exited && Now() < deadline &&
               Api("GetCapture",nullptr) == list) {
            ProcessSentMessages();
            if (current_thread == InputThread()) DrainInput();
            User::Message msg{};
            if (!User::PeekMessage(&msg,0,0x200,0x20a,true) &&
                !User::PeekMessage(&msg,0,0x100,0x108,true) &&
                !User::PeekMessage(&msg,0,0x12,0x12,true)) {
                Suspend(Idle);
                continue;
            }
            if (msg.message == 0x12) {
                User::PostMessage(0,0x12,msg.wparam,0);
                break;
            }
            if (msg.message == 0x100 && msg.wparam == 0x1b) break;
            if (msg.message == up) {
                point = {msg.x,msg.y};
                dropped = true;
                break;
            }
        }
        if (Api("GetCapture",nullptr) == list) Api("ReleaseCapture",nullptr);
        if (!dropped || !User::IsWindow(list)) return 1;
        const unsigned screen[] = {unsigned(point.x),unsigned(point.y)};
        if (Api("WindowFromPoint",screen) != list || !User::ScreenToClient(list,&point)) return 1;
        Gdi::RECT area{};
        if (!User::GetClientRect(list,&area) || area.right > 32767 || area.bottom > 32767 ||
            point.x < 0 || point.x >= area.right ||
            point.y < 0 || point.y >= area.bottom) return 1;
        const unsigned mem = Allocate(64);
        if (!mem) return 1;
        const int hit[6] = {point.x,point.y};
        const unsigned target = Store(mem,hit,sizeof hit) ? Send(list,0x1012,0,mem) : source;
        // Dropping onto another object needs a file transfer. Leave the
        // selection in place until an IDropTarget accepts the data.
        if (target != ~0u || right || (User::Style(list) & 0x100)) {
            Free(mem);
            return 1;
        }
        struct Icon { unsigned index; Gdi::POINT pos; };
        Icon icons[256];
        unsigned count = 0, index = ~0u;
        bool selected = false;
        auto coord = [](int n) { return n >= -32768 && n <= 32767; };
        int dx = point.x - int(nm[8]), dy = point.y - int(nm[9]);
        while ((index = Send(list,0x100c,index,2)) != ~0u) { // LVNI_SELECTED
            Gdi::RECT bounds{};
            Gdi::POINT pos{};
            Write32(mem,0);
            if (count == 256 || (count && index <= icons[count-1].index) ||
                !Send(list,0x100e,index,mem) || !Read(mem,&bounds,sizeof bounds) ||
                !Send(list,0x1010,index,mem) || !Read(mem,&pos,sizeof pos) ||
                !coord(pos.x) || !coord(pos.y) || !coord(bounds.left) || !coord(bounds.top) ||
                !coord(bounds.right) || !coord(bounds.bottom)) {
                Free(mem);
                return 1;
            }
            icons[count++] = {index,pos};
            if (index == source) selected = true;
            if (bounds.left + dx < 0) dx = -bounds.left;
            if (bounds.top + dy < 0) dy = -bounds.top;
            if (bounds.right + dx > area.right) dx = area.right - bounds.right;
            if (bounds.bottom + dy > area.bottom) dy = area.bottom - bounds.bottom;
        }
        if (selected && (dx || dy)) {
            for (unsigned i = 0; i < count; ++i) {
                const auto &icon = icons[i];
                const Gdi::POINT pos{icon.pos.x+dx,icon.pos.y+dy};
                if (Store(mem,&pos,sizeof pos)) Send(list,0x1031,icon.index,mem); // LVM_SETITEMPOSITION32
            }
            if (Send(list,0x1037,0,0) & 0x80000) Send(list,0x1016,5,0); // LVS_EX_SNAPTOGRID
        }
        Free(mem);
        return 1;
    }
