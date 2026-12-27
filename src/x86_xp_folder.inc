// SPDX-License-Identifier: GPL-2.0-or-later
// The XP cabinet owns both the shell view and its relative child PIDLs.
    API_CASE("XpFolderNotify") {
        unsigned lv[12] = {};
        if (!a[3] || !virtual_memory.Access(a[3],12,false) || !Read(a[3],lv,12) ||
            User::Parent(lv[0]) != a[0] || !XpLuna::Class(lv[0],"SysListView32")) return 0;
        const bool reset = int(lv[2]) == -104; // LVN_DELETEALLITEMS
        const bool activate = int(lv[2]) == -114; // LVN_ITEMACTIVATE
        if (activate) {
            if (!virtual_memory.Access(a[3],16,false) || !Read(a[3]+12,&lv[3],4) || lv[3] == ~0u) return 0;
        } else if (!reset) {
            // LVN_GETDISPINFOW, LVIF_IMAGE. Keep text and details with XP.
            if (int(lv[2]) != -177 || !virtual_memory.Access(a[3],sizeof lv,true) ||
                !Read(a[3],lv,sizeof lv) || (lv[3] & 3) != 2 || lv[5]) return 0;
        }
        // Explorer's Tiles view owns the shared, 48-pixel XP image list.
        // Let DefView resolve its icons and keep them on refresh. Only
        // the separate thumbnail view owns a disposable image list.
        if (!activate && FindModule(XpDisplay::controls) != ModuleCapacity &&
            Send(lv[0],0x108f,0,0) == 4) return 0; // LVM_GETVIEW, LV_VIEW_TILE
        const unsigned mem = Allocate(1024);
        if (!mem) return 0;
        const auto comctl = FindModule("COMCTL32.DLL");
        const auto shell = FindModule("SHELL32.DLL");
        const unsigned list = activate ? 0 : Send(lv[0],0x1002,0,0);
        unsigned width = 0, height = 0;
        if (!activate) {
            const auto size = ModuleProcedure(comctl,"ImageList_GetIconSize",0);
            const unsigned args[] = {list,mem,mem+4};
            if (!list || !size || !Call(size,args,3)) { Free(mem); return 0; }
            width = Read32(mem);
            height = Read32(mem+4);
            if (width<=32 || height<=32 || width>256 || height>256) { Free(mem); return 0; }
        }
        if (reset) {
            // F5 removes all items but preserves the per-view image list.
            // Reclaim its old images before Explorer enumerates again.
            const unsigned remove = ModuleProcedure(comctl,"ImageList_Remove",0);
            const unsigned clear[] = {list,~0u};
            if (remove) Call(remove,clear,2);
            Free(mem);
            return 0; // DefView still releases its child item identifiers.
        }
        // CWM_GETISHELLBROWSER returns a borrowed IShellBrowser pointer.
        // QueryActiveShellView, IFolderView::GetFolder and ::Item give us a
        // child PIDL that is meaningful in this cabinet, even for shortcuts
        // under the virtual My Documents root.
        const unsigned browser = Send(User::Parent(a[0]),0x407,0,0);
        auto invoke = [&](unsigned object, unsigned index, unsigned count, const unsigned *args) {
            unsigned table = 0, slot = 0;
            if (!object || !virtual_memory.Access(object,4,false) || !Read(object,&table,4) ||
                !table || table > ~0u-4*(index+1) || !virtual_memory.Access(table+4*index,4,false) ||
                !Read(table+4*index,&slot,4) || !slot) return 0x80004002u;
            unsigned params[9] = {object};
            if (count > 1) memcpy(params+1,args,4*(count-1));
            return Call(slot,params,count);
        };
        const unsigned viewArgs[] = {mem};
        const unsigned active = !invoke(browser,15,2,viewArgs) ? Read32(mem) : 0;
        constexpr unsigned iidView[] = {0xcde725b0,0x4519ccc9,0x5d327e91,0xceb4fa72};
        constexpr unsigned iidFolder[] = {0x214e6,0,0xc0,0x46000000};
        Store(mem+4,iidView,sizeof iidView);
        const unsigned bindArgs[] = {mem+4,mem};
        const unsigned view = !invoke(active,0,3,bindArgs) ? Read32(mem) : 0;
        Store(mem+4,iidFolder,sizeof iidFolder);
        const unsigned folder = !invoke(view,5,3,bindArgs) ? Read32(mem) : 0;
        const unsigned itemArgs[] = {activate ? lv[3] : lv[4],mem};
        const unsigned child = !invoke(view,6,3,itemArgs) ? Read32(mem) : 0;
        // IShellFolder::GetDisplayNameOf(SHGDN_FORPARSING) returns an
        // allocated STRRET_WSTR for the XP file system folder.
        const unsigned pathArgs[] = {child,0x8000,mem};
        const unsigned path = child && !invoke(folder,11,4,pathArgs) && !Read32(mem) ? Read32(mem+4) : 0;
        char extension[8]{};
        if (path && path <= ~0u-520) {
            unsigned n = 0;
            for (unsigned i=0; i<260; ++i) {
                char16_t ch = 0;
                if (!Read(path+2*i,&ch,2)) { n = 0; break; }
                if (!ch) break;
                if (ch == '.') n = 0;
                else if (!n || ch == '\\' || ch == '/' || ch >= 128 || n+1 == sizeof extension) {
                    n = 0;
                    continue;
                }
                extension[n++] = char(ch);
            }
            extension[n] = 0;
        }
        // Use IPersistFile to bind only supported in-process classes.
        auto load = [&](const XpShell::Class &cls, const unsigned (&iid)[4]) {
            constexpr unsigned persist[] = {0x10b,0,0xc0,0x46000000};
            Store(mem+4,persist,sizeof persist);
            Store(mem+20,cls.id,sizeof cls.id);
            const unsigned create[] = {mem+20,0,1,mem+4,mem};
            const unsigned file = !XpExplorerApi("XPCreateLocalClass",create) ? Read32(mem) : 0;
            const unsigned open[] = {path,0};
            unsigned result = 0;
            if (file) {
                Store(mem+4,iid,sizeof iid);
                if (!invoke(file,5,3,open) && !invoke(file,0,3,bindArgs)) result = Read32(mem);
                invoke(file,2,1,nullptr);
            }
            return result;
        };
        unsigned handled = 0;
        if (activate) {
            // Resolve a real shell link; ordinary files and directories
            // continue through DefView's normal context menu handler.
            constexpr unsigned iidLink[] = {0x214f9,0,0xc0,0x46000000};
            const unsigned link = !strcasecmp(extension,".lnk") ? load(XpShell::Link,iidLink) : 0;
            const unsigned arguments[] = {mem,260};
            const bool simple = link && !invoke(link,10,3,arguments) && !(Read32(mem) & 0xffffu);
            const unsigned target = simple && !invoke(link,4,2,viewArgs) ? Read32(mem) : 0;
            const unsigned resolve = ModuleProcedure(shell,"SHGetPathFromIDListW",0);
            const unsigned args[] = {target,mem};
            if (link) invoke(link,2,1,nullptr);
            unsigned attrib = ~0u;
            if (target && resolve && Call(resolve,args,2)) {
                const unsigned input[16] = {mem};
                if (XpUnicodeApi("GetFileAttributesW",input,attrib) && attrib != ~0u && (attrib & 16)) {
                    const unsigned browse[] = {target,1}; // SBSP_SAMEBROWSER | SBSP_ABSOLUTE
                    handled = !invoke(browser,11,3,browse);
                }
            }
            if (target) XpExplorerApi("CoTaskMemFree",&target);
        } else {
            constexpr unsigned extract[] = {0xbb2e617c,0x11d10920,0xc0000b9a,0xc1d6c24f};
            auto setting = [&](const char *key, const char *property, const char *expected) {
                auto &store = registry.store;
                const Registry::Value *v = nullptr;
                unsigned node = 0;
                bool created = false;
                return !store.Open(store.roots[0],key,false,node,created) &&
                       !store.Query(node,property,v) && v && v->type == 1 && v->data &&
                       v->size == strlen(expected)+1 && !v->data[v->size-1] &&
                       !strcasecmp(reinterpret_cast<const char *>(v->data),expected);
            };
            const bool image = *extension && setting(extension,"PerceivedType","image") &&
                setting("SystemFileAssociations\\image\\shellex\\{BB2E617C-0920-11D1-9A0B-00C04FC2D6C1}","",
                        "{3F30C968-480A-4C6C-862D-EFC0897BB84B}");
            const unsigned extractor = image ? load(XpShell::ImageExtractor,extract) : 0;
            // Ask the installed XP IExtractImage for a synchronous
            // thumbnail of exactly the size used by this image list.
            unsigned source = 0;
            if (extractor) {
                const unsigned dims[] = {width,height,0,0}; // SIZE, priority, flags
                Store(mem,dims,sizeof dims);
                const unsigned location[] = {mem+16,260,mem+8,mem,32,mem+12};
                if (!invoke(extractor,3,7,location)) {
                    Write32(mem,0);
                    if (!invoke(extractor,4,2,viewArgs)) source = Read32(mem);
                }
                invoke(extractor,2,1,nullptr);
            }
            const unsigned getIcon = ModuleProcedure(shell,"SHGetFileInfoW",0);
            const unsigned info[] = {path,0,mem,692,0x120}; // SHGFI_ICON | SHGFI_ADDOVERLAYS
            const unsigned icon = !source && path && getIcon && Call(getIcon,info,5) ? Read32(mem) : 0;
            int w = 0, h = 0;
            const unsigned dc = Gdi::CreateCompatibleDC();
            Gdi::BITMAPINFO header{{40,int(width),-int(height),1,32,0,4*width*height,0,0,0,0}};
            const unsigned dib[] = {dc,mem,0,mem+40,0,0};
            const unsigned bitmap = dc && Store(mem,&header,sizeof header) ? GdiApi("CreateDIBSection",dib) : 0;
            const unsigned old = bitmap ? Gdi::SelectObject(dc,bitmap) : 0;
            bool ok = false;
            if (old) {
                Gdi::PatBlt(dc,0,0,width,height,Gdi::WHITENESS);
                if (source && Gdi::BitmapDimensions(source,w,h) && w>0 && h>0) {
                    const unsigned from = Gdi::CreateCompatibleDC(dc);
                    const unsigned keep = from ? Gdi::SelectObject(from,source) : 0;
                    if (keep) {
                        // SHIMGVW supplies a bottom-up DIB in this adapter.
                        // Copy the extracted thumbnail without resampling.
                        ok = unsigned(w) <= width && unsigned(h) <= height;
                        const int x = (int(width)-w)/2, y = (int(height)-h)/2;
                        for (int row=0; ok && row<h; ++row)
                            ok = Gdi::BitBlt(dc,x,y+row,w,1,from,0,h-1-row,Gdi::SRCCOPY);
                        Gdi::SelectObject(from,keep);
                    }
                    if (from) Gdi::DeleteDC(from);
                } else if (icon) {
                    const unsigned draw[] = {dc,(width-32)/2,(height-32)/2,icon,32,32,0,0,3};
                    ok = ImageApi("DrawIconEx",draw);
                }
                Gdi::SelectObject(dc,old);
            }
            if (dc) Gdi::DeleteDC(dc);
            if (source) Gdi::DeleteObject(source);
            if (icon) ImageApi("DestroyIcon",&icon);
            const unsigned add = ModuleProcedure(comctl,"ImageList_Add",0);
            const unsigned addArgs[] = {list,bitmap,0};
            const unsigned index = ok && add ? Call(add,addArgs,3) : ~1u;
            if (bitmap) Gdi::DeleteObject(bitmap);
            // LVIF_DI_SETITEM caches this result on the actual list item,
            // including I_IMAGENONE on failure. Returning I_IMAGECALLBACK
            // would continuously request the same thumbnail on redraw.
            Write32(a[3]+12,lv[3]|0x1000u);
            Write32(a[3]+40,index == ~0u ? ~1u : index);
            handled = 1;
        }
        if (child) XpExplorerApi("CoTaskMemFree",&child);
        if (path) XpExplorerApi("CoTaskMemFree",&path);
        if (folder) invoke(folder,2,1,nullptr);
        if (view) invoke(view,2,1,nullptr);
        if (active) invoke(active,2,1,nullptr);
        Free(mem);
        return handled;
    }
