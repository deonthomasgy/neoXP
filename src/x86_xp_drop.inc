// SPDX-License-Identifier: GPL-2.0-or-later
// A DefView is an OLE drop target in its owning apartment. Explorer
// controls the effect, collisions, progress, undo and all file operations.
    API_CASE("RegisterDragDrop")
    API_CASE("RevokeDragDrop")
    API_CASE("XPDeliverDrop")
    API_CASE("XPDesktopDrop") {
        auto read = [&](unsigned p,void *dst,unsigned size) {
            return p && virtual_memory.Access(p,size,false) && Read(p,dst,size);
        };
        auto method = [&](unsigned obj,unsigned slot) {
            unsigned table=0,fn=0;
            if (read(obj,&table,4) && table && table<=~0u-4*(slot+1)) read(table+4*slot,&fn,4);
            return fn;
        };
        auto release = [&](unsigned obj) {
            if (const unsigned fn=method(obj,2)) Call(fn,&obj,1);
        };
        auto &targets = xp_explorer_objects.targets;
        auto registered = [&](unsigned hwnd) {
            for (auto &target : targets)
                if (target.window==hwnd && target.thread==User::WindowThread(hwnd)) return target.object;
            return 0u;
        };
        if (API_IS(name,"RegisterDragDrop") || API_IS(name,"RevokeDragDrop")) {
            const unsigned hwnd = a[0];
            if (!User::IsWindow(hwnd) || User::WindowProcess(hwnd)!=process_id ||
                User::WindowThread(hwnd)!=ThreadId()) return 0x80040102; // DRAGDROP_E_INVALIDHWND
            const bool add = API_IS(name,"RegisterDragDrop");
            XpDropTarget *empty = nullptr;
            for (auto &target : targets) {
                if (!target.window) { if (!empty) empty=&target; continue; }
                if (target.window!=hwnd) continue;
                if (add) return 0x80040101;
                const unsigned object=target.object;
                target={};
                release(object);
                return 0;
            }
            if (!add) return 0x80040100;
            if (!XpLuna::Class(hwnd,"Progman") && !XpLuna::Class(hwnd,"SHELLDLL_DefView") &&
                !(XpLuna::Class(hwnd,"SysListView32") && XpLuna::Class(User::Parent(hwnd),"SHELLDLL_DefView")))
                return 0x80004001;
            if (!empty) return 0x8007000e;
            const unsigned retain=method(a[1],1);
            if (!retain || !method(a[1],2) || !method(a[1],3) || !method(a[1],6)) return 0x80070057;
            Call(retain,a+1,1);
            *empty={hwnd,ThreadId(),a[1]};
            return 0;
        }
        const unsigned mem = Allocate(128+256*4);
        if (!mem) return 0;
        auto deliver = [&](unsigned object,unsigned data,unsigned keys,unsigned x,unsigned y) {
            const unsigned enter=method(object,3), over=method(object,4);
            const unsigned leave=method(object,5), drop=method(object,6);
            if (!enter || !over || !leave || !drop || !data) return 0u;
            const unsigned effect = mem+64;
            unsigned args[] = {object,data,keys,x,y,effect};
            Write32(effect,7); // DROPEFFECT_COPY | MOVE | LINK
            const unsigned started = Call(enter,args,6);
            if (started) return 0u;
            const unsigned hover[] = {object,keys,x,y,effect};
            Write32(effect,7);
            const unsigned hovering = Call(over,hover,5);
            if (hovering || !(Read32(effect)&7)) {
                Call(leave,&object,1);
                return 0u;
            }
            args[2] &= ~3u;
            Write32(effect,7);
            const unsigned status=Call(drop,args,6);
            return status ? 0u : Read32(effect)&7;
        };
        constexpr unsigned iid[] = {0x10e,0,0xc0,0x46000000}; // IDataObject
        auto &pending = xp_explorer_objects.drop;
        if (API_IS(name,"XPDeliverDrop")) {
            unsigned result = 0;
            const auto work = pending;
            const unsigned target = registered(a[0]);
            const unsigned retain = method(target,1);
            if (work.window==a[0] && work.message==a[1] && work.stream && retain &&
                User::WindowThread(a[0])==ThreadId() && Store(mem,iid,sizeof iid)) {
                pending.stream = 0;
                Call(retain,&target,1);
                const unsigned load[] = {work.stream,mem,mem+16};
                if (!XpExplorerApi("CoGetInterfaceAndReleaseStream",load)) {
                    const unsigned data=Read32(mem+16);
                    result = deliver(target,data,work.keys,work.x,work.y);
                    release(data);
                }
                release(target);
            }
            Free(mem);
            return result;
        }
        const unsigned list=a[0], source=a[1], target=a[2], keys=a[3], dest=a[6];
        if (target==source || User::WindowProcess(list)!=process_id ||
            User::WindowThread(list)!=ThreadId() || !XpLuna::Class(list,"SysListView32")) {
            Free(mem);
            return 0;
        }
        auto child = [&](unsigned index,bool destination) {
            unsigned item[16] = {4,index}; // LVIF_PARAM
            if (!Store(mem,item,sizeof item) || !Send(list,0x104b,0,mem) || !read(mem,item,sizeof item))
                return 0u;
            if (XpShell::DesktopFile(item[8],read)) return item[8];
            const unsigned folder = destination ? XpShell::DesktopFolder(item[8],read) : 0;
            return folder==5 || folder==10 ? item[8] : 0u;
        };
        const unsigned frame = User::Parent(User::Parent(list));
        const bool desk = XpLuna::Class(frame,"Progman");
        const unsigned get = desk ? ModuleProcedure(FindModule("SHELL32.DLL"),"SHGetDesktopFolder",0) : 0;
        const unsigned desktop = get && !Call(get,&mem,1) ? Read32(mem) : 0;
        const unsigned query = method(desktop,10); // IShellFolder::GetUIObjectOf
        auto ui = [&](unsigned count,unsigned items,unsigned type) {
            const unsigned id[] = {type,0,0xc0,0x46000000};
            const unsigned args[] = {desktop,list,count,items,mem,0,mem+16};
            if (!query || !Store(mem,id,sizeof id)) return 0u;
            Write32(mem+16,0);
            return Call(query,args,7) ? 0 : Read32(mem+16);
        };
        unsigned result=0, data=0;
        if (desk) {
            unsigned index=~0u,count=0;
            bool selected = false;
            while ((index=Send(list,0x100c,index,2))!=~0u) {
                const unsigned pidl = child(index,false);
                if (count==256 || !pidl || index==target) { selected=false; break; }
                if (index==source) selected = true;
                Write32(mem+128+count++*4,pidl);
            }
            if (selected) data = ui(count,mem+128,0x10e);
        } else {
            // Child PIDLs in a cabinet are relative to its active view.
            // IShellView::GetItemObject(SVGIO_SELECTION) owns their binding.
            const unsigned browser = Send(frame,0x407,0,0);
            const unsigned active = method(browser,15), viewArgs[] = {browser,mem};
            const unsigned view = active && !Call(active,viewArgs,2) ? Read32(mem) : 0;
            const unsigned select = method(view,15), args[] = {view,1,mem,mem+16};
            if (select && Store(mem,iid,sizeof iid) && !Call(select,args,4)) data=Read32(mem+16);
            release(view);
        }
        if (data && dest==list && desk) {
            const unsigned pidl = child(target,true);
            Write32(mem+64,pidl);
            const unsigned object = pidl ? ui(1,mem+64,0x122) : 0; // IDropTarget
            result = deliver(object,data,keys,a[4],a[5]);
            release(object);
        } else if (data && !pending.window && User::WindowProcess(dest)==process_id) {
            const unsigned parent = User::Parent(dest);
            const unsigned window = registered(dest) ? dest : registered(parent) ? parent : User::Parent(parent);
            const unsigned save[] = {mem,data,mem+16};
            const unsigned object = registered(window);
            const unsigned message = RegisterMessage("neoXP DefView drop");
            if (object && User::WindowThread(window)==ThreadId()) {
                const unsigned retain=method(object,1);
                if (retain) {
                    Call(retain,&object,1);
                    result = deliver(object,data,keys,a[4],a[5]);
                    release(object);
                }
            } else if (object && message && Store(mem,iid,sizeof iid) &&
                       !XpExplorerApi("CoMarshalInterThreadInterfaceInStream",save)) {
                pending={window,message,Read32(mem+16),keys,a[4],a[5]};
                result = Send(window,message,0,0);
                if (pending.stream) XpExplorerApi("XpStreamRelease",&pending.stream);
                pending={};
            }
        }
        release(data);
        release(desktop);
        Free(mem);
        return result;
    }
