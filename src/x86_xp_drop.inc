// SPDX-License-Identifier: GPL-2.0-or-later
// Both endpoints of a desktop file drag belong to the same XP shell
// apartment. Resolve the actual selected children and hit item through
// IShellFolder. XP owns the drop effect, collision prompts, undo and move.
    API_CASE("XPDesktopDrop") {
        const unsigned list=a[0], source=a[1], target=a[2], keys=a[3];
        if (target==~0u || target==source || User::WindowProcess(list)!=process_id ||
            User::WindowThread(list)!=ThreadId() || !XpLuna::Class(list,"SysListView32")) return 0;
        const unsigned get = ModuleProcedure(FindModule("SHELL32.DLL"),"SHGetDesktopFolder",0);
        if (!get) return 0;
        const unsigned mem = Allocate(128+256*4);
        if (!mem) return 0;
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
        auto child = [&](unsigned index,bool destination) {
            unsigned item[16] = {4,index}; // LVIF_PARAM
            if (!Store(mem,item,sizeof item) || !Send(list,0x104b,0,mem) || !read(mem,item,sizeof item))
                return 0u;
            if (XpShell::DesktopFile(item[8],read)) return item[8];
            const unsigned folder = destination ? XpShell::DesktopFolder(item[8],read) : 0;
            return folder==5 || folder==10 ? item[8] : 0u;
        };
        const unsigned desktop = Call(get,&mem,1) ? 0 : Read32(mem);
        const unsigned query = method(desktop,10); // IShellFolder::GetUIObjectOf
        auto ui = [&](unsigned count,unsigned items,unsigned iid) {
            const unsigned id[] = {iid,0,0xc0,0x46000000};
            const unsigned args[] = {desktop,list,count,items,mem,0,mem+16};
            if (!query || !Store(mem,id,sizeof id)) return 0u;
            Write32(mem+16,0);
            return Call(query,args,7) ? 0 : Read32(mem+16);
        };
        unsigned index=~0u,count=0;
        bool selected = false;
        while ((index=Send(list,0x100c,index,2))!=~0u) {
            const unsigned pidl = child(index,false);
            if (count==256 || !pidl || index==target) { selected=false; break; }
            if (index==source) selected = true;
            Write32(mem+128+count++*4,pidl);
        }
        const unsigned data = selected ? ui(count,mem+128,0x10e) : 0; // IDataObject
        const unsigned pidl = data ? child(target,true) : 0;
        Write32(mem+64,pidl);
        const unsigned object = pidl ? ui(1,mem+64,0x122) : 0; // IDropTarget
        const unsigned enter=method(object,3),leave=method(object,5),drop=method(object,6);
        unsigned result = 0;
        if (enter && leave && drop) {
            const unsigned effect = mem+64;
            unsigned args[] = {object,data,keys,a[4],a[5],effect};
            Write32(effect,7); // DROPEFFECT_COPY | MOVE | LINK
            const unsigned entered=Call(enter,args,6);
            if (!entered) {
                if (Read32(effect)&7) {
                    args[2] &= ~3u;
                    Write32(effect,7);
                    const unsigned status=Call(drop,args,6);
                    if (!status) result = Read32(effect)&7;
                } else Call(leave,&object,1);
            }
        }
        release(object);
        release(data);
        release(desktop);
        Free(mem);
        return result;
    }
