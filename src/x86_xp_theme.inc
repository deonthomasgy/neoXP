// SPDX-License-Identifier: GPL-2.0-or-later
// XP's DV2ControlHost creates, measures and paints the real Start menu.
// Only advertise the theme class whose parts we can supply. An unknown
// class must return a null HTHEME so Explorer can use its normal fallback.
    API_CASE("IsOS") {
        // XP Explorer uses OS_WELCOMELOGONUI to select the local account
        // tile. Leave unrelated shell tests with the guest implementation.
        if (a[0] == 27) return XpLuna::start_panel;
        const unsigned proc = ModuleProcedure(FindModule("SHLWAPI.DLL"),nullptr,437);
        return proc ? Call(proc,a,1) : 0;
    }
    API_CASE("SHGetUserPicturePathW") {
        if (!a[2]) return 0x80070057;
        constexpr char pictures[] = "C:\\Documents and Settings\\All Users\\Application Data\\Microsoft\\User Account Pictures\\";
        char16_t path[260] = {};
        unsigned size = 2;
        constexpr const char *filespec[] = {"neoXP.bmp", "Default Pictures\\chess.bmp"};
        for (const char *file : filespec) {
            char candidate[260];
            snprintf(candidate,sizeof candidate,"%s%s",pictures,file);
            unsigned node = 0;
            if (files.store.Lookup(candidate,node)) continue;
            unsigned i = 0;
            for (; candidate[i]; ++i) path[i] = candidate[i];
            size = (i+1)*2;
            break;
        }
        if (!virtual_memory.Access(a[2],size,true) || !Store(a[2],path,size)) return 0x80070057;
        return path[0] ? 0 : 0x80070002;
    }
    API_CASE("IsAppThemed") return XpLuna::enabled;
    API_CASE("EnableThemeDialogTexture") {
        // Property pages draw the standard dialog background. Let
        // COMCTL fall back when the requested Tab texture is unavailable.
        if (!User::IsWindow(a[0])) return 0x80070578u;
        return a[1]&2 ? 0x80004001u : 0;
    }
    API_CASE("OpenThemeData") {
        constexpr char16_t start[] = u"StartPanel";
        char16_t cls[sizeof start/2];
        if (!XpLuna::start_panel || !a[1] || !virtual_memory.Access(a[1],sizeof cls,false) ||
            !Read(a[1],cls,sizeof cls)) return 0;
        for (unsigned i=0; i<sizeof cls/2; ++i) {
            auto fold = [](char16_t ch) { return ch >= 'a' && ch <= 'z' ? ch-32 : int(ch); };
            if (fold(cls[i]) != fold(start[i])) return 0;
        }
        return XpLuna::panel_handle;
    }
    API_CASE("CloseThemeData") return XpLuna::Lookup(a[0],0) ? 0 : 0x80070006;
    API_CASE("DrawThemeText")
    API_CASE("GetThemeTextExtent") {
        // Explorer supplies the font and the actual display name to its
        // owner-drawn account label. Draw small offsets in a private RECT
        // so that DrawText cannot alter the caller's layout.
        const bool measure = API_IS(name,"GetThemeTextExtent");
        const auto *p = XpLuna::Lookup(a[0],a[2]);
        const unsigned at = measure ? a[7] : a[8];
        Gdi::RECT bounds{};
        if (!p || !a[4] || !a[8] || !Gdi::ValidDC(a[1]) ||
            (at && (!virtual_memory.Access(at,sizeof bounds,false) || !Read(at,&bounds,sizeof bounds))) ||
            bounds.left < -32768 || bounds.top < -32768 || bounds.right > 32765 || bounds.bottom > 32765 ||
            bounds.left > bounds.right || bounds.top > bounds.bottom ||
            (measure && !virtual_memory.Access(a[8],sizeof bounds,true))) return 0x80070057;
        const unsigned rect = Allocate(sizeof bounds);
        if (!rect) return 0x8007000e;
        const unsigned flags = (a[6] & ~0x10400u) | (measure ? 0x400u : 0u);
        const unsigned args[] = {a[1],a[4],a[5],rect,flags};
        const auto mode = Gdi::SetBkMode(a[1],Gdi::TRANSPARENT);
        const auto color = Gdi::GetTextColor(a[1]);
        auto draw = [&](int delta, unsigned ink) {
            const Gdi::RECT area = {bounds.left+delta,bounds.top+delta,bounds.right+delta,bounds.bottom+delta};
            unsigned value = 0;
            Gdi::SetTextColor(a[1],ink);
            return Store(rect,&area,sizeof area) && XpUnicodeApi("DrawTextW",args,value);
        };
        const bool header = p->image == XpLuna::UserPane;
        if (header && !measure) {
            draw(2,Gdi::RGB(9,66,139));
            draw(1,Gdi::RGB(9,66,139));
        }
        bool ok = draw(0,header ? 0xffffff : color);
        if (measure && ok) ok = Read(rect,&bounds,sizeof bounds) && Store(a[8],&bounds,sizeof bounds);
        Gdi::SetTextColor(a[1],color);
        Gdi::SetBkMode(a[1],mode);
        Free(rect);
        return ok ? 0 : 0x80004005;
    }
    API_CASE("GetThemeBool")
    API_CASE("GetThemeColor")
    API_CASE("GetThemeRect")
    API_CASE("GetThemeFont")
    API_CASE("GetThemePartSize")
    API_CASE("GetThemeMargins")
    API_CASE("GetThemeBackgroundContentRect")
    API_CASE("DrawThemeBackgroundEx")
    API_CASE("DrawThemeBackground") {
        constexpr unsigned invalid = 0x80070057, missing = 0x80070490;
        const bool property = API_IS(name,"GetThemeBool") || API_IS(name,"GetThemeColor") ||
                              API_IS(name,"GetThemeRect");
        const auto *part = XpLuna::Lookup(a[0],a[property ? 1 : 2]);
        if (!part) return invalid;
        const auto &p = *part;
        auto out = [&](unsigned address, const auto &value) {
            return address && virtual_memory.Access(address,sizeof value,true) &&
                   Store(address,&value,sizeof value) ? 0u : invalid;
        };
        if (API_IS(name,"GetThemeRect")) {
            if (a[3] != 5002) return missing; // TMT_DEFAULTPANESIZE
            return out(a[4],Gdi::RECT{0,0,p.width,p.height});
        }
        if (API_IS(name,"GetThemeBool"))
            return p.image == XpLuna::UserPane && a[3] == 5001 ? out(a[4],1u) : missing;
        if (API_IS(name,"GetThemeColor")) {
            unsigned color;
            switch (a[3]) {
            case 3803: // TMT_TEXTCOLOR
                color = p.image == XpLuna::Places ? Gdi::RGB(10,36,106) :
                    p.image == XpLuna::UserPane || p.image == XpLuna::Logoff ?
                    0xffffff : Gdi::RGB(55,55,56);
                break;
            case 1610: color = Gdi::RGB(128,128,128); break; // TMT_CAPTIONTEXT
            case 1627: // TMT_HOTTRACKING
                color = p.image == XpLuna::Places ? Gdi::RGB(80,150,248) :
                    p.image == XpLuna::Logoff ? 0xffffff : Gdi::RGB(48,112,208);
                break;
            default: return missing;
            }
            return out(a[4],color);
        }
        if (API_IS(name,"GetThemeFont")) {
            if (a[4] != 210) return missing; // TMT_FONT
            const bool user = p.image == XpLuna::UserPane;
            struct Font {
                int height, width, escapement, orientation, weight;
                unsigned char italic, underline, strike, charset, precision, clip, quality, family;
                char16_t face[32];
            } f{};
            static_assert(sizeof f == 92, "LOGFONTW");
            f.height = user ? -19 : -11;
            f.weight = p.image == XpLuna::More ? 700 : 400;
            f.charset = 1;
            constexpr char16_t header[] = u"Franklin Gothic Medium", text[] = u"Tahoma";
            if (user) memcpy(f.face,header,sizeof header);
            else memcpy(f.face,text,sizeof text);
            return out(a[5],f);
        }
        if (API_IS(name,"GetThemeMargins"))
            return a[4] == 3602 ? out(a[6],p.margins) : missing;
        if (API_IS(name,"GetThemePartSize")) return out(a[6],Gdi::SIZE{p.width,p.height});
        auto rectangle = [&](unsigned address, Gdi::RECT &r) {
            return address && virtual_memory.Access(address,sizeof r,false) &&
                Read(address,&r,sizeof r) && r.left >= -32768 && r.top >= -32768 &&
                r.right <= 32767 && r.bottom <= 32767 && r.right >= r.left && r.bottom >= r.top;
        };
        Gdi::RECT r{}, clip{};
        if (!rectangle(a[4],r)) return invalid;
        if (API_IS(name,"GetThemeBackgroundContentRect"))
            return out(a[5],Gdi::RECT{r.left+p.margins.left,r.top+p.margins.top,
                                       r.right-p.margins.right,r.bottom-p.margins.bottom});
        unsigned clipping = a[5];
        if (API_IS(name,"DrawThemeBackgroundEx") && a[5]) {
            unsigned options[2];
            if (!virtual_memory.Access(a[5],24,false) || !Read(a[5],options,8) ||
                options[0] < 24) return invalid;
            clipping = (options[1]&1) ? a[5]+8 : 0; // DTBG_CLIPRECT
        }
        if (clipping && !rectangle(clipping,clip)) return invalid;
        if (p.image == XpLuna::Count || r.right == r.left || r.bottom == r.top) return 0;
        auto image = a[3] == 2 && p.hot != XpLuna::Count ? p.hot : p.image;
        const int saved = Gdi::SaveDC(a[1]);
        if (!saved) return invalid;
        if (clipping) Gdi::IntersectClipRect(a[1],clip.left,clip.top,clip.right,clip.bottom);
        const bool ok = LunaPart(a[1],image,r);
        Gdi::RestoreDC(a[1],saved);
        if (ok) User::DrawingChanged(a[1]);
        return ok ? 0 : invalid;
    }
