// SPDX-License-Identifier: GPL-2.0-or-later
// Only Explorer's standalone desktop list reaches this handler. XP's
// drag image helper expects an OLE drop service. Local placement uses
// the real list's selection, icon positions and hit test instead.
#include "x86_xp_drop.inc"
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
        unsigned keys=0;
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
                keys = (msg.wparam & 12) | button;
                break;
            }
        }
        if (Api("GetCapture",nullptr) == list) Api("ReleaseCapture",nullptr);
        if (!dropped || !User::IsWindow(list)) return 1;
        const unsigned screen[] = {unsigned(point.x),unsigned(point.y)};
        const unsigned dest = Api("WindowFromPoint",screen);
        if (dest != list) {
            if (dest && User::WindowProcess(dest)==process_id && XpLuna::ListDefView(dest)) {
                const unsigned args[] = {list,source,~0u,keys,screen[0],screen[1],dest};
                XpExplorerApi("XPDesktopDrop",args);
            }
            return 1;
        }
        if (!User::ScreenToClient(list,&point)) return 1;
        Gdi::RECT area{};
        if (!User::GetClientRect(list,&area) || area.right > 32767 || area.bottom > 32767 ||
            point.x < 0 || point.x >= area.right ||
            point.y < 0 || point.y >= area.bottom) return 1;
        const unsigned mem = Allocate(64);
        if (!mem) return 1;
        const int hit[6] = {point.x,point.y};
        const unsigned target = Store(mem,hit,sizeof hit) ? Send(list,0x1012,0,mem) : source;
        if (target != ~0u) {
            Free(mem);
            const unsigned args[] = {list,source,target,keys,screen[0],screen[1],list};
            XpExplorerApi("XPDesktopDrop",args);
            return 1;
        }
        if (!XpLuna::Class(User::Parent(User::Parent(list)),"Progman") ||
            right || (User::Style(list) & 0x100)) {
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
            // The XP view saves its native, resolution-specific ItemPos
            // list during Refresh. Wait until the drag notification returns.
            User::PostMessage(User::Parent(list),0x111,0x7103,0);
        }
        Free(mem);
        return 1;
    }
    API_CASE("XPDesktopViewMode") {
        // XP writes ColInfo and ItemPos on Refresh but omits Mode until
        // logoff. A fresh session skips the saved positions without it.
        // Use only the desktop's current shell bag and preserve its mode.
        auto &store = registry.store;
        const auto hkcu = store.roots[1];
        unsigned root = 0, bag = 0, slot = 0;
        bool created = false;
        const Registry::Value *v = nullptr;
        if (store.Open(hkcu,"Software\\Microsoft\\Windows\\Shell\\BagMRU",false,root,created) ||
            store.Query(root,"NodeSlot",v) || !v || v->type != 4 || v->size != 4 || !v->data) return 0;
        memcpy(&slot,v->data,4);
        char path[96] = {};
        snprintf(path,sizeof path,"Software\\Microsoft\\Windows\\Shell\\Bags\\%u\\Desktop",slot);
        if (!store.Open(hkcu,path,false,bag,created) && bag == a[0] && store.Query(bag,"Mode",v) == 2) {
            const unsigned mode = 1; // FVM_ICON
            store.Set(bag,"Mode",4,&mode,sizeof mode);
        }
        return 0;
    }
    API_CASE("XPDesktopChanged") {
        // The mounted drive has no NT change broker. Refresh the shell's
        // desktop view for a successful change in its actual profile path.
        const unsigned shell = ShellWindow();
        if (!XpRuntime::standalone || !XpLuna::Class(shell,"Progman") ||
            User::WindowProcess(shell) != process_id) return 0;
        unsigned key = 0;
        bool created = false;
        const Registry::Value *value = nullptr;
        if (registry.store.Open(registry.store.roots[1],
                "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders",false,key,created) ||
            registry.store.Query(key,"Desktop",value) || !value || value->type != 1 ||
            !value->data || !value->size || value->size > 260 || value->data[value->size-1]) return 0;
        char desktop[260] = {};
        if (files.FullPath(reinterpret_cast<const char *>(value->data),desktop)) return 0;
        bool refresh = false;
        auto parent = [&](unsigned name) {
            char path[260]{};
            if (!name || files.FullPath(ReadString(name),path)) return Files::Invalid;
            char *end = strrchr(path,'\\');
            if (!end || !end[1]) return Files::Invalid;
            // The XP volume uses RECYCLED, whose children are DcN.ext on
            // drive C. Map those records to the virtual Recycle Bin.
            if (end==path+11 && !strncasecmp(path+2,"\\RECYCLED",9) &&
                (end[1]|32)=='d' && (end[2]|32)==(path[0]|32) && end[3]>='0' && end[3]<='9') {
                refresh = true;
                return Files::Invalid-1;
            }
            if (end==path+2) ++end;
            *end=0;
            if (!strcasecmp(path,desktop)) refresh = true;
            unsigned id=0;
            return files.store.Lookup(path,id) ? Files::Invalid : id;
        };
        const unsigned from=parent(a[0]), to=parent(a[1]);
        // Explorer needs the new PIDL in every view. Only the view
        // performing an in-place rename should select the new item.
        unsigned editor = 0, item = Files::Invalid;
        auto &rename = xp_explorer_objects.rename_message;
        if (from == to && from < Files::Invalid-1) {
            const auto focus = User::GetFocus();
            const auto list = XpLuna::Class(focus,"Edit") ? User::Parent(focus) : focus;
            const auto view = XpLuna::ListDefView(list);
            char path[260]{};
            if (view && User::WindowThread(view) == ThreadId() &&
                !files.FullPath(ReadString(a[1]),path) && !files.store.Lookup(path,item)) {
                if (!rename) rename = RegisterMessage("neoXP DefView rename");
                if (rename) editor = view;
            }
        }
        if (from!=Files::Invalid || to!=Files::Invalid) {
            // Other XP views belong to different apartments. Let each
            // resolve its current PIDL after the index and move finish.
            auto &message = xp_explorer_objects.change_message;
            if (!message) message = RegisterMessage("neoXP DefView change");
            for (const char *klass : {"CabinetWClass","ExploreWClass"}) {
                unsigned frame = 0;
                while (message && (frame = User::FindWindowEx(0,frame,klass,nullptr))) {
                    if (User::WindowProcess(frame) != process_id) continue;
                    const auto view = User::FindWindowEx(frame,0,"SHELLDLL_DefView",nullptr);
                    if (view && (view != editor || !User::PostMessage(view,rename,from,item)))
                        User::PostMessage(view,message,from,to);
                }
            }
        }
        if (!refresh) return 0;
        const unsigned view = User::FindWindowEx(shell,0,"SHELLDLL_DefView",nullptr);
        if (view && view == editor && User::PostMessage(view,rename,from,item)) return 1;
        return view && User::PostMessage(view,0x111,0x7103,0);
    }
#include "x86_xp_view_change.inc"
