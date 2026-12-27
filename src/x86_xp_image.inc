// SPDX-License-Identifier: GPL-2.0-or-later
// XP ThemeUI asks an HTML preview object for IPersistFile and IExtractImage.
// Adapt just its temporary wallpaper document to the installed XP image
// provider. Keep both interface pointers and one refcount in guest memory.
    API_CASE("XpPreviewWrap")
    API_CASE("XpPreviewQuery")
    API_CASE("XpPreviewAddRef")
    API_CASE("XpPreviewRelease")
    API_CASE("XpPreviewClass")
    API_CASE("XpPreviewDirty")
    API_CASE("XpPreviewLoad")
    API_CASE("XpPreviewSave")
    API_CASE("XpPreviewSaved")
    API_CASE("XpPreviewCurrent")
    API_CASE("XpPreviewLocation")
    API_CASE("XpPreviewExtract") {
        struct Preview {
            unsigned fileTable, imageTable, refs, file, image;
            unsigned fileMethods[9], imageMethods[5];
            char16_t picture[260];
            unsigned decoded;
        } h{};
        constexpr unsigned fileTable = offsetof(Preview,fileMethods);
        constexpr unsigned imageTable = offsetof(Preview,imageMethods);
        constexpr unsigned picture = offsetof(Preview,picture);
        constexpr unsigned persist[] = {0x10b,0,0xc0,0x46000000};
        constexpr unsigned unknown[] = {0,0,0xc0,0x46000000};
        constexpr unsigned extract[] = {0xbb2e617c,0x11d10920,0xc0000b9a,0xc1d6c24f};
        constexpr unsigned invalid = 0x80070057, noInterface = 0x80004002;
        auto call = [&](unsigned object, unsigned index, unsigned count, const unsigned *args) {
            unsigned table = 0, slot = 0;
            if (!object || !Read(object,&table,4) || !table || table > ~0u-4*(index+1) ||
                !Read(table+4*index,&slot,4) || !slot) return noInterface;
            unsigned params[7] = {object};
            if (count > 1) memcpy(params+1,args,4*(count-1));
            return Call(slot,params,count);
        };
        if (API_IS(name,"XpPreviewWrap")) {
            auto method = [&](const char *symbol,unsigned argc) {
                const auto slot = FindImport("NEOXP.EXPLORER",symbol);
                return slot ? GateBase+16*(slot-1) : NewImport("NEOXP.EXPLORER",symbol,argc);
            };
            const unsigned methods[] = {
                method("XpPreviewQuery",3), method("XpPreviewAddRef",1), method("XpPreviewRelease",1),
                method("XpPreviewClass",2), method("XpPreviewDirty",1), method("XpPreviewLoad",3),
                method("XpPreviewSave",3), method("XpPreviewSaved",2), method("XpPreviewCurrent",2),
                method("XpPreviewLocation",7), method("XpPreviewExtract",2)
            };
            const unsigned p = Allocate(sizeof h);
            Write32(a[1],0);
            bool ok = p && Store(p,extract,sizeof extract);
            for (auto slot : methods) if (!slot) ok = false;
            const unsigned query[] = {p,p+16};
            if (!ok || call(a[0],0,3,query) || !(h.image = Read32(p+16))) {
                call(a[0],2,1,nullptr);
                if (p) Free(p);
                return ok ? noInterface : 0x8007000e;
            }
            h.fileTable = p+fileTable;
            h.imageTable = p+imageTable;
            h.file = a[0];
            h.refs = 1;
            memcpy(h.fileMethods,methods,sizeof h.fileMethods);
            memcpy(h.imageMethods,methods,12);
            memcpy(h.imageMethods+3,methods+9,8);
            if (!Store(p,&h,sizeof h)) {
                call(h.image,2,1,nullptr);
                call(h.file,2,1,nullptr);
                Free(p);
                return invalid;
            }
            Write32(a[1],p);
            return 0;
        }
        unsigned p = a[0], table = 0;
        if (p < 4 || p > ~0u-sizeof h || !Read(p,&table,4)) return invalid;
        if (table == p+imageTable-4) p -= 4;
        if (!virtual_memory.Access(p,sizeof h,true) || !Read(p,&h,sizeof h) || !h.refs ||
            h.fileTable != p+fileTable || h.imageTable != p+imageTable) return invalid;
        if (API_IS(name,"XpPreviewRelease")) {
            if (--h.refs) Write32(p+8,h.refs);
            else {
                call(h.image,2,1,nullptr);
                call(h.file,2,1,nullptr);
                Free(p);
            }
            return h.refs;
        }
        if (API_IS(name,"XpPreviewQuery")) {
            if (h.refs == ~0u) return invalid;
            unsigned iid[4]{};
            if (!Read(a[1],iid,sizeof iid) || !a[2] || !virtual_memory.Access(a[2],4,true)) return invalid;
            const bool img = !memcmp(iid,extract,sizeof iid);
            if (!img && memcmp(iid,persist,sizeof iid) && memcmp(iid,unknown,sizeof iid)) {
                Write32(a[2],0);
                return noInterface;
            }
            Write32(a[2],p+(img ? 4 : 0));
            Write32(p+8,h.refs+1);
            return 0;
        }
        if (API_IS(name,"XpPreviewAddRef")) { if (h.refs < ~0u) Write32(p+8,++h.refs); return h.refs; }
        if (API_IS(name,"XpPreviewClass")) return call(h.file,3,2,a+1);
        if (API_IS(name,"XpPreviewDirty")) return call(h.file,4,1,a+1);
        if (API_IS(name,"XpPreviewLoad")) {
            constexpr char16_t wrapper[] = u"C:\\WINDOWS\\TEMP\\PrePict.htm";
            char16_t path[sizeof wrapper/2] = {};
            if (a[2] || !a[1] || !virtual_memory.Access(a[1],sizeof path,false) ||
                !Read(a[1],path,sizeof path)) return invalid;
            for (unsigned i = 0; i < sizeof path/2; ++i) {
                auto fold = [](char16_t c) { return c >= 'A' && c <= 'Z' ? c+32 : int(c); };
                if (fold(path[i]) != fold(wrapper[i])) return invalid;
            }
            unsigned handle = 0, status = 0, size = 0, done = 0;
            if (files.Open("C:\\WINDOWS\\TEMP\\PrePict.htm",1,3,3,0x80,handle,status)) return 0x80004005;
            char16_t html[1024] = {};
            const bool ok = !files.Size(handle,size) && size && size <= sizeof html && !(size&1) &&
                            !files.Read(handle,html,size,done) && done == size;
            files.Close(handle);
            if (!ok || !XpDisplay::PreviewPicture({html,size/2},h.picture)) return invalid;
            const unsigned args[] = {p+picture,a[2]};
            if (!Store(args[0],h.picture,sizeof h.picture)) return invalid;
            return call(h.file,5,3,args);
        }
        if (API_IS(name,"XpPreviewSave")) return call(h.file,6,3,a+1);
        if (API_IS(name,"XpPreviewSaved")) return call(h.file,7,2,a+1);
        if (API_IS(name,"XpPreviewCurrent")) return call(h.file,8,2,a+1);
        if (API_IS(name,"XpPreviewLocation")) return call(h.image,3,7,a+1);
        if (!a[1] || !virtual_memory.Access(a[1],4,true)) return invalid;
        Write32(a[1],0);
        if (!h.picture[0] || h.picture[259]) return 0x8000ffff;
        // Decode the original picture, even when the JPEG does not contain
        // an embedded thumbnail. The native DIB conversion and XP GDI+
        // use opposite scanline orders here. Flip only the preview bitmap.
        const unsigned lib = FindModule(XpDisplay::imaging);
        const auto open = ModuleProcedure(lib,"GdipLoadImageFromFile",0);
        const auto create = ModuleProcedure(lib,"GdipCreateHBITMAPFromBitmap",0);
        const auto flip = ModuleProcedure(lib,"GdipImageRotateFlip",0);
        const auto close = ModuleProcedure(lib,"GdipDisposeImage",0);
        if (!open || !create || !flip || !close) return 0x80004001;
        const unsigned args[] = {p+picture,p+unsigned(offsetof(Preview,decoded))};
        if (Call(open,args,2)) return 0x80004005;
        const unsigned bmp[] = {Read32(args[1]),a[1],0xffffffffu};
        const unsigned orient[] = {bmp[0],6}; // RotateNoneFlipY
        const bool ok = !Call(flip,orient,2) && !Call(create,bmp,3);
        Call(close,bmp,1);
        return ok ? 0 : 0x80004005;
    }
