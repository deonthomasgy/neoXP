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
        if (!XpRuntime::standalone && copy && header[6] >= 2 && header[6] <= 23 && !(header[1] & 8) &&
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
    API_CASE("TransparentBlt") {
        // XP DirectUI stretches the shellstyle header in strips. Sample
        // the source before applying the colour key, then copy consecutive
        // opaque pixels together through the DC's normal mapping and clip.
        const unsigned width = a[3], height = a[4], sw = a[8], sh = a[9];
        if (a[0] == a[5]) { last_error = 120; return 0; }
        if (!width || !height || !sw || !sh || width > 4096 || height > 4096 ||
            sw > 4096 || sh > 4096 || int(a[1]) > 0x7fffffff-int(width) ||
            int(a[2]) > 0x7fffffff-int(height) || int(a[6]) > 0x7fffffff-int(sw) ||
            int(a[7]) > 0x7fffffff-int(sh)) {
            last_error = 87;
            return 0;
        }
        for (unsigned row = 0; row < height; ++row) {
            const int y = int(a[7]) + int(row*sh/height);
            unsigned first = 0, source = 0;
            for (unsigned i = 0; i <= width; ++i) {
                const unsigned x = i*sw/width;
                bool opaque = false;
                if (i < width) {
                    const auto pixel = Gdi::GetPixel(a[5],int(a[6])+int(x),y);
                    if (pixel == ~0u) return 0;
                    opaque = pixel != a[10];
                }
                if (opaque && first < i && x == source+i-first) continue;
                if (i > first && !Gdi::BitBlt(a[0],int(a[1])+int(first),int(a[2])+int(row),i-first,1,
                                               a[5],int(a[6])+int(source),y,0xcc0020)) return 0;
                first = opaque ? i : i+1;
                source = x;
            }
        }
        User::DrawingChanged(a[0]);
        return 1;
    }
    API_CASE("XpDesktopPage") {
        unsigned previous = 0;
        return a[0] && read(a[1],&previous,4) && !previous && write(a[1],a,4);
    }
    API_CASE("XpSheetSubclass") {
        const unsigned apply = 0x3021;
        // The compatibility Background page predates ThemeUI. Couple it
        // to a PSM_CHANGED from the visible Themes page only. Changing the
        // visual style in Appearance must preserve a custom wallpaper.
        if (!XpRuntime::standalone && a[1] == 0x468 && sheet && sheet->app == this &&
            User::IsVisible(a[2]) && User::GetDlgItem(a[2],0x44d) &&
            User::FindWindowEx(a[2],0,"ThemePreview",nullptr)) sheet->theme_changed = true;
        if (a[1] == 0x111 && (a[2] == apply ||
            (a[2] == 1 && User::IsEnabled(User::GetDlgItem(a[0],apply))))) {
            const unsigned args[] = {a[0],3,a[2] == 1 ? 3u : 4u};
            Call(a[5],args,3);
            if (sheet && sheet->app == this && sheet->theme_changed) {
                const unsigned selected = sheet->background;
                sheet->theme_changed = false;
                sheet->background = 0;
                auto wallpaper = [&] {
                    const char *file = selected == 1 ? "C:\\WINDOWS\\Resources\\Themes\\Luna.theme" :
                                                       "C:\\WINDOWS\\Resources\\Themes\\Windows Classic.theme";
                    // Only apply the two installed defaults, using the
                    // same Active Desktop service as the Background page.
                    auto matchesIni = [&](const char *field, const char *wanted) {
                        char value[260] = {};
                        ProfileString("Control Panel\\Desktop",field,"?",value,sizeof value,file);
                        return Same(value,wanted);
                    };
                    unsigned image = 0;
                    if (!matchesIni("TileWallpaper","0") || !matchesIni("WallpaperStyle","2") ||
                        !matchesIni("Wallpaper",selected == 1 ? "%WinDir%web\\wallpaper\\Bliss.bmp" : "") ||
                        (selected == 1 && files.store.Lookup("C:\\WINDOWS\\Web\\Wallpaper\\Bliss.bmp",image)))
                        return false;
                    constexpr char16_t bliss[] = u"C:\\WINDOWS\\Web\\Wallpaper\\Bliss.bmp";
                    const unsigned create = ModuleProcedure(FindModule("OLE32.DLL"),"CoCreateInstance",0);
                    const unsigned data[] = {
                        0x75048700,0x11d0ef1f,0x60008898,0xf9acde97, // CLSID_ActiveDesktop
                        0xf490eb00,0x11d11240,0x60008898,0xf9acde97, // IID_IActiveDesktop
                        0,8,2,0 // object, WALLPAPEROPT {size,WPSTYLE_STRETCH}, empty string
                    };
                    const unsigned temp = Allocate(sizeof data+sizeof bliss);
                    unsigned make[] = {temp,0,1,temp+16,temp+32}, table = 0, methods[8] = {};
                    bool ok = false;
                    if (temp && create && write(temp,data,sizeof data) && write(temp+48,bliss,sizeof bliss)) {
                        const unsigned hr = Call(create,make,5);
                        const unsigned self = Read32(temp+32);
                        if (!hr && read(self,&table,4) && read(table,methods,sizeof methods)) {
                            const unsigned set[] = {self,temp+(selected == 1 ? 48u : 44u),0};
                            const unsigned options[] = {self,temp+36,0};
                            const unsigned apply[] = {self,7}; // AD_APPLY_ALL
                            ok = methods[5] && !Call(methods[5],set,3) &&
                                methods[7] && !Call(methods[7],options,3) &&
                                methods[3] && !Call(methods[3],apply,2);
                            if (methods[2]) Call(methods[2],&self,1);
                        }
                    }
                    if (temp) Free(temp);
                    return ok;
                };
                if (selected && !wallpaper())
                    MessageBox(a[0],"The selected theme's desktop background could not be applied.","Display Properties",0x30);
            }
            if (sheet && sheet->app == this && sheet->restart) {
                sheet->restart = false;
                MessageBox(a[0],"Restart neoXP to use the selected visual style.","Visual Style",0x40);
            }
        }
        const unsigned forward = ModuleProcedure(FindModule("COMCTL32.DLL"),nullptr,413);
        return forward ? Call(forward,a,4) : 0;
    }
    API_CASE("SHGetFolderPathW") {
        if ((a[1] & ~0x8000u) == 0x38 && !a[2] && a[3] <= 1 && XpDisplay::luna) {
            const char16_t path[] = u"C:\\WINDOWS\\Resources";
            return write(a[4],path,sizeof path) ? 0 : 0x80004003;
        }
        const auto fn = ModuleProcedure(FindModule("SHELL32.DLL"),"SHGetFolderPathW",0);
        return fn ? Call(fn,a,5) : 0x80004001;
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
    API_CASE("GetThemeSysColor") {
        if (a[0]-XpDisplay::preview >= XpLuna::size_count || a[1] >= 31) return Api("GetSysColor",a+1);
        const unsigned c = XpLuna::colors[a[1]];
        return Gdi::RGB(c>>16,c>>8,c);
    }
    API_CASE("CloseThemeFile")
    API_CASE("OpenThemeDataFromFile") {
        // The opaque theme-file handle carries its size in the spare low
        // bits of the page-aligned datafile mapping (bit zero marks data).
        const unsigned module = a[0] & ~6u, index = (a[0]>>1)&3;
        auto *view = index < XpLuna::size_count ? DatafileAt(module) : nullptr;
        const bool close = API_IS(name,"CloseThemeFile");
        if (!view || !Same(view->path,XpDisplay::style)) return close ? 0x80070006 : 0;
        if (close) return FreeDatafileModule(module) ? 0 : 0x80070006;
        return XpDisplay::luna && XpDisplay::supported_style && view->size == XpDisplay::style_size &&
            !memcmp(view->file,XpDisplay::supported_style,view->size) && !a[1] && !a[2] && !a[3] ?
            XpDisplay::preview + index : 0;
    }
    API_CASE("CloseThemeData")
        return XpDisplay::luna && a[0]-XpDisplay::preview < XpLuna::size_count ? 0 : 0x80070006;
    API_CASE("ThemeMetricFromFile") {
        const unsigned index = a[0]-XpDisplay::preview;
        if (index >= XpLuna::size_count) return 0;
        const auto &scale = XpLuna::sizes[index];
        switch (a[1]) {
        case 5: return XpLuna::border;
        case 2: case 3: return scale.scroll;
        case 30: return scale.caption-2;
        case 31: return scale.caption;
        case 52: case 53: return scale.small;
        case 54: case 55: return scale.menu;
        default: return Api("GetSystemMetrics",a+1);
        }
    }
    API_CASE("GetThemeSysBool")
        if (a[0]-XpDisplay::preview < XpLuna::size_count && a[1] == 1001) return 1; // TMT_FLATMENUS
        last_error = 120; return 0;
    API_CASE("ThemeFontFromFile") {
        if (a[0]-XpDisplay::preview >= XpLuna::size_count || a[1] < 801 || a[1] > 806) return 0x80070057;
        const auto &font = XpLuna::fonts[a[1]-801];
        struct {
            int height, width, escapement, orientation;
            unsigned weight;
            unsigned char italic, underline, strike, charset, precision, clip, quality, family;
            char16_t face[32];
        } f{};
        static_assert(sizeof f == 92,"LOGFONTW");
        f.height = -Gdi::PointsToPixels(XpLuna::sizes[a[0]-XpDisplay::preview].points[a[1]-801]);
        f.weight = font.weight;
        f.charset = 1;
        for (unsigned i=0; i<31 && font.face[i]; ++i) f.face[i] = font.face[i];
        return write(a[2],&f,sizeof f) ? 0 : 0x80004003;
    }
    API_CASE("ThemeFileInfo")
    API_CASE("GetThemeSysString") return 0x80004001;
    API_CASE("DrawThemePreview") {
        // XP's Themes and Appearance pages supply a private preview DC.
        // Render the selected style using the host's installed Luna strips,
        // the guest wallpaper and the localized sample strings in ThemeUI.
        const unsigned dc = a[0], theme = FindModule(XpDisplay::theme);
        Gdi::RECT r = {};
        if (!XpDisplay::luna || theme >= ModuleCapacity || !Gdi::ValidDC(dc) ||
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
        const unsigned index = lunaSize(a[5]);
        const auto &scale = XpLuna::sizes[index < XpLuna::size_count ? index : XpLuna::active_size];
        const int caption = int(scale.caption), menu = int(scale.menu);
        auto font = [&](unsigned role) {
            const auto &style = XpLuna::fonts[role];
            if (!write(temp,style.face,unsigned(strlen(style.face))+1)) return 0u;
            const unsigned args[] = {unsigned(-Gdi::PointsToPixels(scale.points[role])),
                                     0,0,0,style.weight,0,0,0,1,0,0,0,0,temp};
            return FontCreateApi("CreateFontA",args);
        };
        const unsigned heading = font(0), text = font(2), gui = 17; // DEFAULT_GUI_FONT
        Gdi::SelectObject(dc,text ? text : Api("GetStockObject",&gui));
        auto title = [&](unsigned id,Gdi::RECT box,unsigned color,bool center = false) {
            const unsigned load[] = {modules[theme].handle,id,temp,128};
            unsigned n = Api("LoadStringA",load);
            char label[128];
            if (!n || n >= sizeof label || !read(temp,label,n)) return false;
            Gdi::SetTextColor(dc,Api("GetSysColor",&color));
            Gdi::SIZE extent = {};
            if (!Gdi::GetTextExtentPoint32A(dc,label,int(n),&extent)) return false;
            const int x = center ? (box.left+box.right-extent.cx)/2 : box.left;
            const int y = (box.top+box.bottom-extent.cy)/2;
            return Gdi::ExtTextOutA(dc,x,y,4,&box,label,n); // ETO_CLIPPED
        };
        auto frame = [&](int x,int y,int w,int h,unsigned id,bool inactive) {
            const int state = inactive ? 1 : 0;
            const int end = x+w;
            const int center = y + (caption-19)/2;
            const unsigned old = heading ? Gdi::SelectObject(dc,heading) : 0;
            const bool painted = fill({x+3,y+caption-1,end-3,y+h-3},15) &&
                LunaPreviewPart(dc,XpLuna::Caption,{x,y,end,y+caption},state) &&
                LunaPreviewPart(dc,XpLuna::Left,{x,y+caption,x+3,y+h-3},state) &&
                LunaPreviewPart(dc,XpLuna::Right,{end-3,y+caption,end,y+h-3},state) &&
                LunaPreviewPart(dc,XpLuna::Bottom,{x,y+h-3,end,y+h},state) &&
                LunaPreviewPart(dc,XpLuna::CloseButton,{end-23,center,end-4,center+19},state*4) &&
                LunaPreviewPart(dc,XpLuna::Close,{end-20,center+3,end-7,center+16},state*4) &&
                title(id,{x+8,y,end-25,y+caption},inactive ? 19 : 9);
            if (old) Gdi::SelectObject(dc,old);
            return painted;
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
        const int x = r.left+(desktop ? 0 : 22), y = r.top+(desktop ? 0 : caption+6);
        const int width = desktop ? w : w-42, height = desktop ? h : h-caption-17;
        const int bar = y+caption;
        bool ok = !(a[1]&1) || frame(r.left+7,r.top+5,w-46,h-46,1451,true);
        if (ok && (a[1]&2))
            ok = frame(x,y,width,height,1450,false) && title(1454,{x+8,bar,x+68,bar+menu},7) &&
                 fill({x+69,bar+1,x+145,bar+menu},13) && title(1456,{x+69,bar,x+145,bar+menu},14,true) &&
                 fill({x+5,bar+menu+2,x+width-5,y+height-5},5) &&
                 title(1460,{x+10,bar+menu+2,x+width-5,bar+2*menu+2},8);
        if (ok && (a[1]&4)) {
            // Keep the active caption visible and fit the message box
            // between it and the lower edge, including at Extra Large.
            const int right = r.right-10, bottom = r.bottom-2;
            const int message = 168+2*(caption-25);
            const int left = right-message, center = (left+right)/2;
            const int top = bottom-caption-63 < bar+2 ? bar+2 : bottom-caption-63;
            const Gdi::RECT button = {center-35,bottom-27,center+35,bottom-4};
            ok = frame(left,top,message,bottom-top,1457,false) &&
                 title(1461,{left+12,top+caption,right-5,button.top},18) &&
                 LunaPreviewPart(dc,XpLuna::Button,button) && title(1458,button,18,true);
        }
        Gdi::RestoreDC(dc,saved);
        if (heading) Api("DeleteObject",&heading);
        if (text) Api("DeleteObject",&text);
        Free(temp);
        return ok && (a[1]&7) ? 0 : 0x80004005;
    }
    API_CASE("EnumThemes")
    API_CASE("EnumThemeColors")
    API_CASE("EnumThemeSizes")
    API_CASE("GetThemeDefaults")
    API_CASE("GetThemeDocumentationProperty")
    API_CASE("OpenThemeFile")
    API_CASE("ThemeApplyOptions")
    API_CASE("SetSystemVisualStyle")
    API_CASE("GetCurrentThemeName") {
        constexpr unsigned missing = 0x80070490, small = 0x8007007a;
        constexpr char16_t style[] = u"C:\\WINDOWS\\Resources\\Themes\\Luna\\luna.msstyles";
        constexpr char16_t color[] = u"NormalColor", size[] = u"NormalSize";
        auto out = [&](unsigned slot, const auto &text) {
            return !a[slot] || (a[slot+1] >= sizeof text / 2 && write(a[slot],text,sizeof text));
        };
        auto writeSize = [&](unsigned slot, unsigned index) {
            if (index == 1) return out(slot,u"LargeFonts");
            if (index == 2) return out(slot,u"ExtraLargeFonts");
            return out(slot,size);
        };
        // Explorer can query the loaded style on an XP-only drive even
        // when the property sheet provider is unavailable.
        if (API_IS(name,"GetCurrentThemeName"))
            return !XpLuna::enabled ? missing : out(0,style) && out(2,color) && writeSize(4,XpLuna::active_size) ? 0 : small;
        if (!XpDisplay::luna) return missing;
        auto supported = [&] {
            if (!XpDisplay::supported_style || !matches(a[0],style)) return false;
            const unsigned module = LoadDatafileModule(XpDisplay::style);
            auto *view = DatafileAt(module);
            const bool ok = view && view->size == XpDisplay::style_size &&
                            !memcmp(view->file,XpDisplay::supported_style,view->size);
            if (module) FreeDatafileModule(module);
            return ok;
        };
        if (API_IS(name,"ThemeApplyOptions")) return supported() ? 0 : 0x80004001;
        if (API_IS(name,"OpenThemeFile")) {
            const unsigned index = lunaSize(a[2]);
            if (a[4] || !matches(a[0],style) || (a[1] && !matches(a[1],color)) ||
                index >= XpLuna::size_count) return 0x80070057;
            const unsigned module = LoadDatafileModule(XpDisplay::style);
            if (!module) return missing;
            const unsigned handle = module | (index<<1);
            if (write(a[3],&handle,4)) return 0;
            FreeDatafileModule(module);
            return 0x80004003;
        }
        if (API_IS(name,"SetSystemVisualStyle")) {
            const bool luna = a[0] != 0;
            const unsigned index = lunaSize(a[2]);
            if (!sheet || sheet->app != this || a[3] || (!luna && (a[1] || a[2])) ||
                (a[1] && !matches(a[1],color)) || index >= XpLuna::size_count) return 0x80070057;
            if (luna && !supported()) return 0x80004001;
            auto &reg = Registry::System();
            unsigned key = 0;
            bool created = false;
            const char *selected = XpLuna::sizes[index].name;
            if (!Registry::Attached() || reg.Open(reg.roots[1],XpDisplay::manager,true,key,created) ||
                (luna && XpRuntime::standalone && reg.Set(key,"SizeName",1,selected,unsigned(strlen(selected))+1)) ||
                reg.Set(key,"ThemeActive",1,luna ? "1" : "0",2) || !Registry::Flush()) return 0x80070005;
            sheet->restart = luna != XpLuna::enabled || (luna && index != XpLuna::active_size);
            return 0;
        }
        const bool list = API_IS(name,"EnumThemes");
        if (list ? !matches(a[0],u"C:\\WINDOWS\\Resources\\Themes") : !matches(a[0],style)) return missing;
        if (API_IS(name,"GetThemeDefaults")) return out(1,color) && out(3,size) ? 0 : small;
        const unsigned module = LoadDatafileModule(XpDisplay::style);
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
        } else if (a[3] && virtual_memory.Access(a[3],3*522,true)) {
            const bool sizes = API_IS(name,"EnumThemeSizes");
            const unsigned count = sizes && XpRuntime::standalone ? XpLuna::size_count : 1;
            char16_t entry[3*261] = {};
            if (a[2] < count && (!a[1] || (sizes ? matches(a[1],color) : lunaSize(a[1]) < XpLuna::size_count))) {
                if (sizes) {
                    const char *name = XpLuna::sizes[a[2]].name;
                    for (unsigned i=0; name[i]; ++i) entry[i] = name[i];
                } else memcpy(entry,color,sizeof color);
                ok = write(a[3],entry,sizeof entry) &&
                     label(sizes ? 3000+a[2] : 1000,a[3]+522,261) &&
                     label(sizes ? 4000+a[2] : 2000,a[3]+1044,261);
            }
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
        if (first == '@') {
            const unsigned index = FindModule(XpDisplay::theme);
            if (index == ModuleCapacity) return 0x80004001;
            constexpr char16_t prefix[] = u"@themeui.dll,-";
            char16_t text[24] = {};
            unsigned n = 0, id = 0;
            while (n < 23) {
                if (a[0] > ~0u-2*n || !read(a[0]+2*n,text+n,2)) return 0x80004003;
                if (!text[n]) break;
                ++n;
            }
            if (n >= 23 || n < sizeof prefix/2 || memcmp(text,prefix,sizeof prefix-2)) return 0x80004001;
            for (unsigned i=sizeof prefix/2-1; i<n; ++i) {
                if (text[i] < '0' || text[i] > '9' || (id = id*10+text[i]-'0') > 65535) return 0x80004001;
            }
            const unsigned load[16] = {modules[index].handle,id,a[1],a[2]};
            unsigned value = 0;
            return XpUnicodeApi("LoadStringW",load,value) && value ? 0 : 0x80070490;
        }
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
            if (sheet && sheet->app == this && sheet->theme_changed && !status && !get && str) {
                constexpr char16_t property[] = u"Theme_SetSelectedEntree";
                constexpr char16_t luna[] = u"C:\\WINDOWS\\Resources\\Themes\\Luna.theme";
                constexpr char16_t classic[] = u"C:\\WINDOWS\\Resources\\Themes\\Windows Classic.theme";
                if (matches(a[1],property))
                    sheet->background = matches(a[2],luna) ? 1 : matches(a[2],classic) ? 2 : 0;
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
