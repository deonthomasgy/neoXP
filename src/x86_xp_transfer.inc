// SPDX-License-Identifier: GPL-2.0-or-later
// The original XP copy engine owns the dialog, conflict choices and shell
// notifications. Translate only its file calls to the mounted guest drive.
    API_CASE("CopyFileExW")
    API_CASE("CopyFileW")
    API_CASE("MoveFileExW")
    API_CASE("MoveFileWithProgressW") {
        auto path = [&](unsigned ptr, char (&out)[260]) {
            if (!ptr) return 87u;
            for (unsigned i=0; i<260; ++i) {
                char16_t c = 0;
                if (ptr > ~0u-2*i-1 || !virtual_memory.Access(ptr+2*i,2,false) || !Read(ptr+2*i,&c,2))
                    return 87u;
                if (!c) { out[i] = 0; return i ? 0u : 3u; }
                const unsigned byte = AnsiNarrow(c);
                if (AnsiWide(byte) != c) return 1113u;
                out[i] = char(byte);
            }
            return 206u;
        };
        char source[260]{}, dest[260]{};
        unsigned error = path(a[0],source);
        if (!error) error = path(a[1],dest);
        if (error) { last_error = error; return 0; }
        const bool move = API_IS(name,"MoveFileExW") || API_IS(name,"MoveFileWithProgressW");
        const bool advanced = API_IS(name,"CopyFileExW");
        const unsigned cancel = advanced ? a[4] : 0;
        unsigned notify = advanced || API_IS(name,"MoveFileWithProgressW") ? a[2] : 0;
        const unsigned flags = advanced ? a[5] : move ? a[API_IS(name,"MoveFileExW") ? 2 : 4] : unsigned(!!a[2]);
        if ((flags & ~(move ? 11u : 3u)) || (cancel && !virtual_memory.Access(cancel,4,false))) {
            last_error = 87;
            return 0;
        }
        auto refresh = [&]() {
            const unsigned changed[] = {move ? String(source) : 0, String(dest)};
            XpExplorerApi("XPDesktopChanged",changed);
            for (unsigned p : changed) if (p) Free(p);
        };
        if (move) {
            char from[260]{}, to[260]{};
            error = files.FullPath(source,from);
            if (!error) error = files.FullPath(dest,to);
            if (!error) error = files.store.Rename(from,to,flags & 1);
            if (error != 17 || !(flags & 2)) {
                if (error) last_error = error;
                else refresh();
                return !error;
            }
        }
        auto progress = [&](unsigned size, unsigned done, unsigned reason, unsigned src, unsigned dst) {
            if (cancel && (!virtual_memory.Access(cancel,4,false) || Read32(cancel))) return 1u;
            if (!notify) return 0u;
            const unsigned args[] = {size,0,done,0,size,0,done,0,1,reason,src,dst,a[3]};
            const unsigned response = Call(notify,args,13);
            if (response == 3) notify = 0; // PROGRESS_QUIET
            return response;
        };
        error = XpTransfer::Copy(files,source,dest,move ? !(flags&1) : (flags&1),progress);
        if (!error && move) {
            char from[260]{};
            if (!files.FullPath(source,from)) files.store.Remove(from,false);
        }
        if (error) last_error = error;
        else refresh();
        return !error;
    }
