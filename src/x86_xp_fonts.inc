// SPDX-License-Identifier: GPL-2.0-or-later
// The Advanced display sheet uses delay imports from SetupAPI to read
// font.inf. The sheet owns its single open INF and all INFCONTEXTs.
    API_CASE("SetupOpenInfFileW") {
        if (!sheet || sheet->app != this || a[1] || !(a[2]&2) || !matches(a[0],u"font.inf")) {
            last_error = 2;
            return ~0u;
        }
        unsigned file = 0, detail = 0, size = 0, done = 0;
        if (files.Open("C:\\WINDOWS\\inf\\font.inf",1,3,3,0,file,detail)) { last_error = 2; return ~0u; }
        std::string text;
        if (!files.Size(file,size) && size && size <= 1024*1024) text.resize(size);
        const bool ok = !text.empty() && !files.Read(file,text.data(),size,done) && done == size;
        files.Close(file);
        if (!ok) { last_error = 13; return ~0u; }
        sheet->fonts = XpDisplay::FontSizes(text);
        if (sheet->fonts.empty()) { last_error = 13; return ~0u; }
        return 1;
    }
    API_CASE("SetupCloseInfFile") {
        if (sheet && sheet->app == this && a[0] == 1) sheet->fonts.clear();
        return 0;
    }
    API_CASE("SetupFindFirstLineW")
    API_CASE("SetupFindNextLine")
    API_CASE("SetupGetIntField")
    API_CASE("SetupGetStringFieldW") {
        if (!sheet || sheet->app != this || sheet->fonts.empty()) { last_error = 6; return 0; }
        unsigned context[] = {1,1,0,0}; // Inf, CurrentInf, Section, Line
        if (API_IS(name,"SetupFindFirstLineW")) {
            if (a[0] != 1 || !matches(a[1],u"Font Sizes") || a[2]) { last_error = 0xe0000102; return 0; }
            return write(a[3],context,sizeof context);
        }
        if (!read(a[0],context,sizeof context) || context[0] != 1 || context[1] != 1 ||
            context[2] || context[3] >= sheet->fonts.size()) { last_error = 87; return 0; }
        if (API_IS(name,"SetupFindNextLine")) {
            if (++context[3] == sheet->fonts.size()) { last_error = 259; return 0; }
            return write(a[1],context,sizeof context);
        }
        const auto &item = sheet->fonts[context[3]];
        if (API_IS(name,"SetupGetIntField")) return a[1] == 1 && write(a[2],&item.dpi,4);
        if (a[1]) { last_error = 87; return 0; }
        const unsigned length = unsigned(item.label.size())+1;
        if (a[4] && !write(a[4],&length,4)) { last_error = 87; return 0; }
        if (!a[2] && !a[3]) return 1;
        if (a[3] < length) { last_error = 122; return 0; }
        char16_t label[256] = {};
        for (unsigned i = 0; i+1 < length; ++i) label[i] = AnsiWide((unsigned char)item.label[i]);
        return write(a[2],label,2*length);
    }
    API_CASE("SetupChangeFontSize") {
        // SYSSETUP normally copies the selected font set from the CD.
        // Both sets already ship on an installed XP drive. Check them
        // before letting ThemeUI commit its own LogPixels DWORDs. The
        // display driver chooses the new set at the next startup.
        if (!sheet || sheet->app != this || User::WindowProcess(a[0]) != process_id) return 87;
        const bool large = matches(a[1],u"120");
        if (!large && !matches(a[1],u"96")) return 87;
        for (const char *font : XpDisplay::RasterFonts[large]) {
            const auto path = std::string("C:\\WINDOWS\\Fonts\\") + font;
            unsigned node = 0;
            if (files.store.Lookup(path.c_str(),node) || (files.store.Get(node)->attributes & 16)) return 2;
        }
        return 0;
    }
