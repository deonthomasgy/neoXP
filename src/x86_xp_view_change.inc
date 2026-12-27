// SPDX-License-Identifier: GPL-2.0-or-later
// Resolve the active folder on the DefView's own apartment. Matching
// mounted nodes avoids refreshing similarly named folders in other views.
    API_CASE("XPFolderChanged") {
        const unsigned hwnd=a[0], frame=User::Parent(hwnd);
        if (User::WindowProcess(hwnd)!=process_id || User::WindowThread(hwnd)!=ThreadId() ||
            !(XpLuna::Class(frame,"CabinetWClass") || XpLuna::Class(frame,"ExploreWClass"))) return 0;
        const unsigned mem = Allocate(560);
        if (!mem) return 0;
        auto read = [&](unsigned p,void *dst,unsigned size) {
            return p && virtual_memory.Access(p,size,false) && Read(p,dst,size);
        };
        auto call = [&](unsigned object,unsigned n,unsigned id=0u) {
            unsigned table=0,fn=0;
            if (!read(object,&table,4) || !table || table>~0u-4*(n+1) ||
                !read(table+4*n,&fn,4) || !fn) return 0u;
            const unsigned args[] = {object,id ? id : mem,mem};
            if (n==2) return Call(fn,args,1);
            Write32(mem,0);
            return Call(fn,args,id ? 3 : 2) ? 0u : Read32(mem);
        };
        // IShellBrowser::QueryActiveShellView, IFolderView::GetFolder,
        // IPersistFolder2::GetCurFolder. The browser pointer is borrowed.
        constexpr unsigned viewId[] = {0xcde725b0,0x4519ccc9,0x5d327e91,0xceb4fa72};
        constexpr unsigned persistId[] = {0x1ac3d9f0,0x11d1175c,0x6000be95,0x4fea9797};
        const unsigned shell = call(Send(frame,0x407,0,0),15);
        const unsigned view = Store(mem+4,viewId,16) ? call(shell,0,mem+4) : 0;
        const unsigned folder = Store(mem+4,persistId,16) ? call(view,5,mem+4) : 0;
        const unsigned pidl = call(folder,5);
        unsigned node = Files::Invalid;
        if (pidl) {
            if (XpShell::DesktopFolder(pidl,read)==10) node=Files::Invalid-1;
            else {
                const unsigned path = ModuleProcedure(FindModule("SHELL32.DLL"),"SHGetPathFromIDListW",0);
                const unsigned resolve[] = {pidl,mem+20};
                if (path && Call(path,resolve,2)) {
                    char name[260]{};
                    for (unsigned i=0;i<260;++i) {
                        char16_t c=0;
                        if (!read(mem+20+2*i,&c,2) || AnsiWide(AnsiNarrow(c))!=c) break;
                        if (!c) {
                            if (files.store.Lookup(name,node)) node=Files::Invalid;
                            break;
                        }
                        name[i]=char(AnsiNarrow(c));
                    }
                }
            }
            XpExplorerApi("CoTaskMemFree",&pidl);
        }
        call(folder,2);
        call(view,2);
        call(shell,2);
        Free(mem);
        return node!=Files::Invalid && (node==a[2] || node==a[3]) &&
            User::PostMessage(hwnd,0x111,0x7103,0);
    }
