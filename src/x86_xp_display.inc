// SPDX-License-Identifier: GPL-2.0-or-later
    API_CASE("GetProcAddress") {
        const auto result = ModuleApi("GetProcAddress",a);
        if (result && a[1] > 65535 && ModuleIndex(a[0]) == FindModule("COMCTL32.DLL") &&
            !strcmp(ReadString(a[1]),"PropertySheetW")) return XpNtImport("COMCTL32.DLL","PropertySheetW",0);
        return result;
    }
    API_CASE("PropertySheetW") {
        // XP ThemeUI applies settings from PSCB_BUTTONPRESSED. Keep the
        // guest's modal property sheet and add this notification to the
        // existing common control via its own subclass API.
        const auto fn = ModuleProcedure(FindModule("COMCTL32.DLL"),"PropertySheetW",0);
        unsigned header[13] = {};
        if (!fn || !read(a[0],header,sizeof header)) return ~0u;
        if (header[0] != sizeof header || (header[1] & 0x500) != 0x100 || !header[9]) return Call(fn,a,1);
        const unsigned copy = Allocate(sizeof header + 160);
        ModalSheet active = {this,header[9],sheet};
        header[9] = XpNtImport("NEOXP.NT","XpSheetCallback",0);
        if (copy && header[6] >= 2 && header[6] <= 23 && !(header[1] & 8) &&
            virtual_memory.Access(header[8],4*header[6],false)) {
            // The 9x shell has CLSID_DispHTMLProperties, but only its
            // IShellPropSheetExt::ReplacePage(CPLPAGE_BACKGROUND) predates
            // XP's theme manager. Insert that real page after Themes.
            const unsigned classes[] = {
                0x3fc0b520,0x11d068a9,0xc000778d,0x2208d74f,
                0x000214e9,0,0xc0,0x46000000,
                0,0
            };
            const unsigned cls = copy + sizeof header;
            const unsigned create[] = {cls,0,1,cls+16,cls+32};
            const unsigned fn = ModuleProcedure(FindModule("OLE32.DLL"),"CoCreateInstance",0);
            const unsigned add = XpNtImport("NEOXP.NT","XpDesktopPage",0);
            if (fn && add && write(cls,classes,sizeof classes) && !Call(fn,create,5)) {
                const unsigned self = Read32(cls+32);
                unsigned table = 0, methods[5] = {};
                const unsigned replace[] = {self,1,add,cls+36};
                if (read(self,&table,4) && read(table,methods,sizeof methods)) {
                    if (methods[4]) Call(methods[4],replace,4);
                    if (methods[2]) Call(methods[2],&self,1);
                }
                const unsigned added = Read32(cls+36);
                if (added) {
                    unsigned pages[24] = {};
                    if (read(header[8],pages,4) && read(header[8]+4,pages+2,4*(header[6]-1))) {
                        pages[1] = added;
                        ++header[6];
                        // Open at Background for the normal desktop command.
                        // Preserve an explicit Control_RunDLL tab selection.
                        const char *line = ReadString(command_line);
                        if (!header[7] && line && !strstr(line,",,")) header[7] = 1;
                        header[8] = cls+40;
                        write(header[8],pages,sizeof pages);
                    }
                }
            }
        }
        if (!copy || !header[9] || !write(copy,header,sizeof header)) {
            if (copy) Free(copy);
            return ~0u;
        }
        sheet = &active;
        const unsigned result = Call(fn,&copy,1);
        sheet = active.previous;
        Free(copy);
        return result;
    }
    API_CASE("XpSheetCallback") {
        auto *active = sheet;
        while (active && active->app != this) active = active->previous;
        if (!active) return 0;
        const unsigned result = Call(active->callback,a,3);
        if (a[1] == 1) {
            const unsigned install = ModuleProcedure(FindModule("COMCTL32.DLL"),nullptr,410);
            const unsigned wndproc = XpNtImport("NEOXP.NT","XpSheetSubclass",0);
            const unsigned args[] = {a[0],wndproc,0,active->callback};
            if (install && wndproc) Call(install,args,4);
        }
        return result;
    }
    API_CASE("XpDesktopPage") {
        unsigned previous = 0;
        return a[0] && read(a[1],&previous,4) && !previous && write(a[1],a,4);
    }
    API_CASE("XpSheetSubclass") {
        const unsigned apply = 0x3021;
        if (a[1] == 0x111 && (a[2] == apply ||
            (a[2] == 1 && User::IsEnabled(User::GetDlgItem(a[0],apply))))) {
            const unsigned args[] = {a[0],3,a[2] == 1 ? 3u : 4u};
            Call(a[5],args,3);
        }
        const unsigned forward = ModuleProcedure(FindModule("COMCTL32.DLL"),nullptr,413);
        return forward ? Call(forward,a,4) : 0;
    }
    API_CASE("SHCreatePropSheetExtArrayW") {
        constexpr char16_t desk[] = u"Software\\Microsoft\\Windows\\CurrentVersion\\Controls Folder\\Desk";
        char16_t key[sizeof desk / 2];
        if (a[0] == 0x80000002 && a[2] && a[2] <= 24 && read(a[1],key,sizeof key) &&
            !memcmp(key,desk,sizeof key)) {
            // The compatibility journal binds this CLSID to PLUSTAB.DLL.
            // Load the installed XP server for the XP Desk array only.
            const unsigned factory = ModuleProcedure(FindModule(XpDisplay::theme),"DllGetClassObject",0);
            const unsigned guids[] = {
                0x41e300e0,0x11ce78b6,0x45449b84,0x00005453, // PlusPack
                1,0,0xc0,0x46000000,                        // IClassFactory
                0x214e9,0,0xc0,0x46000000,                  // IShellPropSheetExt
                0
            };
            const unsigned local[] = {0x40,8+a[2]*4};
            const unsigned array = Api("LocalAlloc",local);
            const unsigned tmp = Allocate(sizeof guids);
            const unsigned get[] = {tmp,tmp+16,tmp+48};
            unsigned instance = 0, vt = 0, methods[4] = {};
            bool ok = false;
            if (factory && array && tmp && write(tmp,guids,sizeof guids) && !Call(factory,get,3) &&
                read(tmp+48,&instance,4) && read(instance,&vt,4) && read(vt,methods,sizeof methods)) {
                const unsigned create[] = {instance,0,tmp+32,array+8};
                ok = methods[3] && !Call(methods[3],create,4);
                if (methods[2]) Call(methods[2],&instance,1);
            }
            if (tmp) Free(tmp);
            if (ok) {
                Write32(array,1);
                Write32(array+4,a[2]);
                return array;
            }
            if (array) Api("LocalFree",&array);
            return 0;
        }
        const auto proc = ModuleProcedure(FindModule("SHELL32.DLL"),nullptr,168);
        if (!proc) return 0;
        const unsigned path = Allocate(1024);
        const unsigned convert[] = {0,0,a[1],~0u,path,1024,0,0};
        const unsigned args[] = {a[0],path,a[2]};
        const unsigned result = path && NlsApi(811,convert) ? Call(proc,args,3) : 0;
        if (path) Free(path);
        return result;
    }
    // XP calls these delay imports on failure paths as well. A missing
    // export otherwise produces a null call instead of ThemeUI's message.
    API_CASE("GetThemeParseErrorInfo") return 0x80070490;
    API_CASE("GetThemeSysColor") return Api("GetSysColor",a+1);
    API_CASE("OpenThemeDataFromFile")
    API_CASE("ThemeColorFromFile")
    API_CASE("GetThemeSysBool") last_error = 120; return 0;
    API_CASE("ThemeFontFromFile")
    API_CASE("OpenThemeFile")
    API_CASE("CloseThemeFile")
    API_CASE("ThemeFileInfo")
    API_CASE("ThemeApplyOptions")
    API_CASE("GetThemeSysString")
    API_CASE("SetSystemVisualStyle") return 0x80004001;
    API_CASE("DrawThemePreview") {
        // XP's Themes and Appearance pages supply a private preview DC.
        // Render the active style using the host's installed Luna strips,
        // the guest wallpaper and the localized sample strings in ThemeUI.
        const unsigned dc = a[0], theme = FindModule(XpDisplay::theme);
        Gdi::RECT r = {};
        if (!XpLuna::enabled || theme >= ModuleCapacity || !Gdi::ValidDC(dc) ||
            !read(a[2],&r,sizeof r) || r.left < 0 || r.top < 0 || r.right > 4096 || r.bottom > 4096 ||
            r.right - r.left < 170 || r.bottom - r.top < 105) return 0x80070057;
        const unsigned temp = Allocate(128);
        if (!temp) return 0x8007000e;
        const int saved = Gdi::SaveDC(dc);
        if (!saved) { Free(temp); return 0x80004005; }
        auto fill = [&](Gdi::RECT box, unsigned color) {
            return Gdi::FillRect(dc,&box,Api("GetSysColorBrush",&color));
        };
        Gdi::SetBkMode(dc,Gdi::TRANSPARENT);
        const unsigned gui = 17; // DEFAULT_GUI_FONT
        Gdi::SelectObject(dc,Api("GetStockObject",&gui));
        auto title = [&](unsigned id,int x,int y,unsigned color) {
            const unsigned load[] = {modules[theme].handle,id,temp,128};
            unsigned n = Api("LoadStringA",load);
            char label[128];
            if (!n || n >= sizeof label || !read(temp,label,n)) return false;
            Gdi::SetTextColor(dc,Api("GetSysColor",&color));
            return Gdi::TextOutA(dc,x,y,label,int(n));
        };
        auto frame = [&](int x,int y,int w,int h,unsigned id,bool inactive) {
            const int state = inactive ? 1 : 0;
            const int end = x+w;
            return fill({x+3,y+24,end-3,y+h-3},15) &&
                LunaPart(dc,XpLuna::Caption,{x,y,end,y+25},state) &&
                LunaPart(dc,XpLuna::Left,{x,y+25,x+3,y+h-3},state) &&
                LunaPart(dc,XpLuna::Right,{end-3,y+25,end,y+h-3},state) &&
                LunaPart(dc,XpLuna::Bottom,{x,y+h-3,end,y+h},state) &&
                LunaPart(dc,XpLuna::CloseButton,{end-23,y+3,end-4,y+22},state*4) &&
                LunaPart(dc,XpLuna::Close,{end-20,y+6,end-7,y+19},state*4) &&
                title(id,x+8,y+6,inactive ? 19 : 9);
        };
        const int w = r.right-r.left, h = r.bottom-r.top;
        const bool desktop = (a[1] & 7) == 2;
        const unsigned wallpaper = User::SystemSettings().wallpaper_bitmap;
        int bw = 0, bh = 0;
        Gdi::RECT sample = {};
        if (desktop && wallpaper && Gdi::GetClipBox(dc,&sample) &&
            !sample.left && !sample.top && sample.right >= r.right && sample.bottom >= r.bottom &&
            sample.right <= 1024 && sample.bottom <= 768 && Gdi::BitmapDimensions(wallpaper,bw,bh)) {
            const unsigned from = Gdi::CreateCompatibleDC(dc);
            const unsigned old = from ? Gdi::SelectObject(from,wallpaper) : 0;
            if (old) {
                // COLORONCOLOR avoids combining neighbouring colour bits
                // when reducing the desktop into the sample bitmap.
                const unsigned stretch[] = {dc,3};
                Api("SetStretchBltMode",stretch);
                const unsigned args[] = {dc,0,0,unsigned(sample.right),unsigned(sample.bottom),
                                         from,0,0,unsigned(bw),unsigned(bh),0xcc0020};
                Api("StretchBlt",args);
                Gdi::SelectObject(from,old);
            }
            if (from) Gdi::DeleteDC(from);
        }
        const int x = r.left+(desktop ? 0 : 22), y = r.top+(desktop ? 0 : 34);
        const int width = desktop ? w : w-42, height = desktop ? h : h-45;
        bool ok = !(a[1]&1) || frame(r.left+7,r.top+5,w-46,h-46,1451,true);
        if (ok && (a[1]&2))
            ok = frame(x,y,width,height,1450,false) && title(1454,x+8,y+28,7) &&
                 fill({x+69,y+26,x+129,y+44},13) && title(1456,x+75,y+28,14) &&
                 fill({x+5,y+46,x+width-5,y+height-5},5) && title(1460,x+10,y+49,8);
        if (ok && (a[1]&4)) {
            const int left = r.right-178, top = r.bottom-90;
            ok = frame(left,top,168,88,1457,false) && title(1461,left+12,top+31,18) &&
                 LunaPart(dc,XpLuna::Button,{left+49,top+53,left+119,top+76}) &&
                 title(1458,left+75,top+58,18);
        }
        Gdi::RestoreDC(dc,saved);
        Free(temp);
        return ok && (a[1]&7) ? 0 : 0x80004005;
    }
    API_CASE("EnumThemes")
    API_CASE("EnumThemeColors")
    API_CASE("EnumThemeSizes")
    API_CASE("GetThemeDefaults")
    API_CASE("GetThemeDocumentationProperty")
    API_CASE("GetCurrentThemeName") {
        constexpr unsigned missing = 0x80070490, small = 0x8007007a;
        if (!XpLuna::enabled) return missing;
        constexpr char16_t style[] = u"C:\\WINDOWS\\Resources\\Themes\\Luna\\luna.msstyles";
        constexpr char16_t color[] = u"NormalColor", size[] = u"NormalSize";
        auto matches = [&](unsigned ptr, const auto &text) {
            char16_t buf[sizeof text/2] = {};
            if (!read(ptr,buf,sizeof buf)) return false;
            auto upper = [](char16_t ch) { return ch >= 'a' && ch <= 'z' ? ch-32 : int(ch); };
            for (unsigned i=0; i<sizeof text/2; ++i) if (upper(buf[i]) != upper(text[i])) return false;
            return true;
        };
        auto out = [&](unsigned slot, const auto &text) {
            return !a[slot] || (a[slot+1] >= sizeof text / 2 && write(a[slot],text,sizeof text));
        };
        if (API_IS(name,"GetCurrentThemeName"))
            return out(0,style) && out(2,color) && out(4,size) ? 0 : small;
        const bool list = API_IS(name,"EnumThemes");
        if (list ? !matches(a[0],u"C:\\WINDOWS\\Resources\\Themes") : !matches(a[0],style)) return missing;
        if (API_IS(name,"GetThemeDefaults")) return out(1,color) && out(3,size) ? 0 : small;
        const unsigned module = LoadDatafileModule("C:\\WINDOWS\\Resources\\Themes\\Luna\\luna.msstyles");
        if (!module) return missing;
        auto label = [&](unsigned id, unsigned address, unsigned count) {
            const unsigned args[16] = {module,id,address,count};
            unsigned value = 0;
            return XpUnicodeApi("LoadStringW",args,value) && value;
        };
        bool ok = false;
        if (list) {
            const unsigned tmp = Allocate(3*522);
            if (a[1] && tmp && write(tmp,style,sizeof style) &&
                label(5000,tmp+522,261) && label(5007,tmp+1044,261)) {
                const unsigned args[] = {0,tmp,tmp+522,tmp+1044,0,a[2]};
                ok = Call(a[1],args,6);
            }
            if (tmp) Free(tmp);
        } else if (API_IS(name,"GetThemeDocumentationProperty")) {
            ok = matches(a[1],u"DisplayName") && label(5000,a[2],a[3]);
        } else if (!a[2] && a[3] && virtual_memory.Access(a[3],3*522,true)) {
            const bool sizes = API_IS(name,"EnumThemeSizes");
            char16_t empty[3*261] = {};
            ok = (!a[1] || (sizes ? matches(a[1],color) : matches(a[1],size))) &&
                 write(a[3],empty,sizeof empty) &&
                 (sizes ? write(a[3],size,sizeof size) : write(a[3],color,sizeof color)) &&
                 label(sizes ? 3000 : 1000,a[3]+522,261) && label(sizes ? 4000 : 2000,a[3]+1044,261);
        }
        FreeDatafileModule(module);
        return ok ? 0 : missing;
    }
    API_CASE("SendDlgItemMessageW") {
        unsigned item = User::GetDlgItem(a[0],a[1]);
        unsigned args[16] = {item,a[2],a[3],a[4]};
        unsigned result = 0;
        return item && XpUnicodeApi("SendMessageW",args,result) ? result : 0;
    }
    API_CASE("SHLoadIndirectString") {
        unsigned short first = 0;
        if (!read(a[0],&first,2) || !a[1] || !a[2]) return 0x80070057;
        if (first == '@') return 0x80004001;
        const unsigned args[16] = {a[1],a[0],a[2]};
        unsigned result = 0;
        return XpUnicodeApi("lstrcpynW",args,result) && result ? 0 : 0x80004003;
    }
    API_CASE("SHPropertyBag_ReadStr")
    API_CASE("SHPropertyBag_WriteStr")
    API_CASE("SHPropertyBag_ReadLong")
    API_CASE("SHPropertyBag_WriteLong")
    API_CASE("SHPropertyBag_ReadDWORD")
    API_CASE("SHPropertyBag_WriteDWORD")
    API_CASE("SHPropertyBag_ReadBOOL")
    API_CASE("SHPropertyBag_WriteBOOL") {
        const bool get = API_IS(name,"SHPropertyBag_ReadStr") || API_IS(name,"SHPropertyBag_ReadLong")
            || API_IS(name,"SHPropertyBag_ReadDWORD") || API_IS(name,"SHPropertyBag_ReadBOOL");
        const bool str = API_IS(name,"SHPropertyBag_ReadStr") || API_IS(name,"SHPropertyBag_WriteStr");
        const bool flag = API_IS(name,"SHPropertyBag_ReadBOOL") || API_IS(name,"SHPropertyBag_WriteBOOL");
        const bool dword = API_IS(name,"SHPropertyBag_ReadDWORD") || API_IS(name,"SHPropertyBag_WriteDWORD");
        const unsigned type = str ? 8 : flag ? 11 : dword ? 19 : 3;
        unsigned vtable = 0, invoke = 0;
        if (!a[1] || !read(a[0],&vtable,4) || !vtable || vtable > ~0u-20 ||
            !read(vtable + (get ? 12 : 16), &invoke,4)
            || !invoke || (get && !a[2])) return 0x80004003;
        unsigned ole = FindModule("OLEAUT32.DLL");
        if (ole == ModuleCapacity) {
            const unsigned library = String("OLEAUT32.DLL");
            if (!library) return 0x8007000e;
            const unsigned handle = ModuleApi("LoadLibraryA",&library);
            Free(library);
            if (!handle) return 0x80004001;
            ole = ModuleIndex(handle);
        }
        const unsigned alloc = ModuleProcedure(ole,"SysAllocString",0);
        const unsigned clear = ModuleProcedure(ole,"VariantClear",0);
        if (!clear || !alloc) return 0x80004001;
        const unsigned mem = Allocate(16);
        if (!mem) return 0x8007000e;
        unsigned v[4] = {type,0,0,0};
        if (!get) {
            v[2] = str ? Call(alloc,a+2,1) : flag ? (a[2] ? 0xffffu : 0u) : a[2];
            if (str && a[2] && !v[2]) { Free(mem); return 0x8007000e; }
        }
        const unsigned args[] = {a[0],a[1],mem,0};
        unsigned status = 0x80004003;
        if (write(mem,v,sizeof v)) {
            status = Call(invoke,args,get ? 4 : 3);
            if (get && !(status & 0x80000000u)) {
                if (!read(mem,v,sizeof v)) status = 0x80004003;
                else if (str && v[0] == type) {
                    const unsigned cp[16] = {a[2],v[2],a[3]};
                    unsigned result = 0;
                    if (!XpUnicodeApi("lstrcpynW",cp,result) || !result) status = 0x80004003;
                } else if (!str && (v[0]==3 || v[0]==19 || v[0]==11)) {
                    const unsigned value = flag ? v[2]!=0 : v[2];
                    if (!write(a[2],&value,4)) status = 0x80004003;
                } else status = 0x80020005;
            }
            Call(clear,&mem,1);
        }
        Free(mem);
        return status;
    }
    API_CASE("DrawCaptionTempW") {
        // The 9x unimplemented W export pops only six arguments. XP and
        // the ANSI caption provider require text followed by flags.
        if (!a[5]) return DrawCaptionApi("DrawCaptionTempA",a);
        const auto temp = Allocate(2048);
        if (!temp) { last_error = 8; return 0; }
        const unsigned convert[] = {0,0,a[5],~0u,temp,2048,0,0};
        const unsigned args[] = {a[0],a[1],a[2],a[3],a[4],temp,a[6]};
        const unsigned result = NlsApi(811,convert) ? DrawCaptionApi("DrawCaptionTempA",args) : 0;
        Free(temp);
        return result;
    }
    API_CASE("EnumDisplayDevicesW") {
        constexpr unsigned small = 424, large = 840;
        unsigned cb = 0;
        if (!read(a[2], &cb, 4) || cb < 328 || cb > large ||
            !virtual_memory.Access(a[2], cb, true)) { last_error = 87; return 0; }
        char adapter[32] = {};
        if (a[0]) {
            for (unsigned i = 0; i < 32; ++i) {
                unsigned short ch = 0;
                if (a[0] > ~0u - 2*i || !read(a[0]+2*i,&ch,2)) return 0;
                if (!ch) break;
                if (i == 31 || AnsiWide(AnsiNarrow(ch)) != ch) return 0;
                adapter[i] = char(AnsiNarrow(ch));
            }
        }
        const auto tmp = Allocate(small + sizeof adapter);
        if (!tmp) { last_error = 8; return 0; }
        const unsigned in[] = {a[0] ? tmp + small : 0, a[1], tmp, a[3]};
        unsigned char bytes[small] = {}, record[large] = {};
        const bool ok = write(tmp,&small,4) && write(tmp+small,adapter,sizeof adapter) &&
                        MonitorsApi("EnumDisplayDevicesA",in) && read(tmp,bytes,small);
        Free(tmp);
        if (!ok) return 0;
        auto widen = [&](unsigned from, unsigned to, unsigned length) {
            for (unsigned i = 0; i < length && bytes[from+i]; ++i) {
                const unsigned short c = AnsiWide(bytes[from+i]);
                memcpy(record + to + 2*i,&c,2);
            }
        };
        widen(4,4,32);
        widen(36,68,128);
        // The sole monitor is active and attached to the adapter.
        if (a[0] && (bytes[164]&1)) bytes[164] |= 2;
        memcpy(record+324,bytes+164,4);
        widen(168,328,128);
        widen(296,584,128);
        return write(a[2]+4,record+4,cb-4);
    }
    API_CASE("EnumDisplaySettingsExW")
    API_CASE("ChangeDisplaySettingsExW")
    API_CASE("ChangeDisplaySettingsW") {
        const bool query = API_IS(name,"EnumDisplaySettingsExW");
        const bool basic = API_IS(name,"ChangeDisplaySettingsW");
        const unsigned mode = a[query ? 2 : basic ? 0 : 1], bad = query ? 0u : unsigned(-5);
        // XP's display applet includes a private 0x40 on both its
        // CDS_TEST and committed changes. Our driver has one adapter.
        const unsigned flags = a[basic ? 1 : 3] & (query ? ~0u : ~0x40u);
        if (!query && !basic && (a[2] || a[4])) return bad;
        if (!basic && a[0]) {
            constexpr char16_t display[] = u"\\\\.\\Display1";
            char16_t device[sizeof display/2] = {};
            if (!read(a[0],device,sizeof device)) return bad;
            auto fold = [](char16_t c) { return c >= 'a' && c <= 'z' ? c-32 : int(c); };
            for (unsigned i=0; i<sizeof display/2; ++i)
                if (fold(device[i]) != fold(display[i])) return bad;
        }
        unsigned char ansi[148] = {}, wide[220] = {};
        unsigned short size = 0;
        if (mode && (mode > ~0u-sizeof wide || !read(mode+68,&size,2) || size < 188 || size > sizeof wide ||
                     !virtual_memory.Access(mode, size, query))) { last_error=87; return bad; }
        if (!mode) return query ? 0 : ChangeDisplaySettings(0,flags);
        if (!query) {
            if (!read(mode,wide,size)) return bad;
            memcpy(ansi+32,wide+64,38); // scalar prefix up to dmFormName
            memcpy(ansi+102,wide+166,sizeof ansi-102);
            ansi[36] = sizeof ansi;
            ansi[37] = ansi[38] = ansi[39] = 0;
        }
        const unsigned tmp = Allocate(sizeof ansi);
        if (!tmp) { last_error=8;return bad; }
        const unsigned get[] = {0,a[1],tmp,flags}, set[] = {0,tmp,0,flags,0};
        unsigned result = bad;
        if (query) {
            if (Api("EnumDisplaySettingsExA",get) && read(tmp,ansi,sizeof ansi)) {
                memcpy(wide+64,ansi+32,38);
                memcpy(wide+166,ansi+102,sizeof ansi-102);
                memcpy(wide+68,&size,2);
                result = write(mode,wide,size);
            }
        } else if (write(tmp,ansi,sizeof ansi)) result = Api("ChangeDisplaySettingsExA",set);
        Free(tmp);
        return result;
    }
