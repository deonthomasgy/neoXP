// SPDX-License-Identifier: GPL-2.0-or-later
// XP SHELL32 checks an item's NT name and attributes before a transfer.
// Resolve names in this process's existing DOS drive map. File handles are
// the very same session handles used by the guest's Win32 calls.
    API_CASE("RtlDosPathNameToNtPathName_U") {
        if (!a[0] || !a[1] || !virtual_memory.Access(a[1],sizeof(UnicodeString),true) ||
            (a[2] && !virtual_memory.Access(a[2],4,true)) ||
            (a[3] && !virtual_memory.Access(a[3],16,true))) return 0;
        char path[260]{}, full[260]{};
        for (unsigned i=0; i<260; ++i) {
            unsigned short c = 0;
            if (a[0] > ~0u-2*i-1 || !read(a[0]+2*i,&c,2)) return 0;
            if (!c) break;
            if (i==259 || AnsiWide(AnsiNarrow(c)) != c) return 0;
            path[i] = char(AnsiNarrow(c));
        }
        if (files.FullPath(path,full)) return 0;
        char16_t buf[264] = u"\\??\\";
        unsigned last = 0, n = 4;
        for (const auto *s=full; *s; ++s) {
            if (*s == '\\') last = n+1;
            buf[n++] = AnsiWide(static_cast<unsigned char>(*s));
        }
        const unsigned bytes = 2*(n+1);
        // XP frees these path buffers with RtlFreeHeap(GetProcessHeap()).
        const unsigned p = ProcessHeapBlock(bytes);
        if (!p) return 0;
        const UnicodeString str{static_cast<unsigned short>(bytes-2),static_cast<unsigned short>(bytes),p};
        const unsigned part = last && last < n ? p+2*last : 0;
        const unsigned relative[4]{}; // always returning an absolute path
        if (!write(p,buf,bytes) || !write(a[1],&str,sizeof str) ||
            (a[2] && !write(a[2],&part,4)) || (a[3] && !write(a[3],relative,sizeof relative))) {
            FreeProcessHeapBlock(p);
            return 0;
        }
        return 1;
    }
    API_CASE("RtlFreeHeap") {
        const unsigned args[] = {a[0] ? a[0] : HeapApi("GetProcessHeap",a),a[1],a[2]};
        return HeapApi("HeapFree",args);
    }
    API_CASE("NtClose")
        if (a[0] == clockToken && XpRuntime::standalone && FindModule(XpCompat::TimeDate) != ModuleCapacity) return 0;
        return files.Close(a[0]) ? 0xc0000008u : 0;
    API_CASE("NtOpenFile")
    API_CASE("NtCreateFile") {
        constexpr unsigned badName = 0xc0000033, unsupported = 0xc00000bb;
        const bool create = API_IS(name,"NtCreateFile");
        const unsigned share = a[create ? 6 : 4], options = a[create ? 8 : 5];
        unsigned attr[6]{};
        UnicodeString str{};
        if (!a[0] || !a[3] || !virtual_memory.Access(a[0],4,true) ||
            !virtual_memory.Access(a[3],8,true) || !read(a[2],attr,sizeof attr)) return BadAddress;
        if (attr[0] != sizeof attr || attr[1] || (share & ~7u)) return 0xc000000d;
        if (!read(attr[2],&str,sizeof str)) return BadAddress;
        char16_t buf[264]{};
        if ((str.length & 1) || str.length > str.maximum || str.length >= sizeof buf ||
            str.length < 14 || !read(str.buffer,buf,str.length) ||
            memcmp(buf,u"\\??\\",8) || buf[5] != ':' || buf[6] != '\\') return badName;
        char path[260]{};
        for (unsigned i=4; i<str.length/2u; ++i) {
            if (!buf[i] || AnsiWide(AnsiNarrow(buf[i])) != buf[i]) return badName;
            path[i-4] = char(AnsiNarrow(buf[i]));
        }
        // A metadata probe never creates, truncates or deletes a file.
        if ((create && (a[7] != 1 || a[10])) || (options & 0x1000)) return unsupported;
        const unsigned access = ((a[1] & 0x80000001) ? 1u : 0u) | ((a[1] & 0x40000006) ? 2u : 0u);
        unsigned handle = 0, detail = 0;
        const bool canDelete = (a[1]&0x10000)!=0, directory = (options&1)!=0;
        if (directory && (!canDelete || (options & 0x40))) return unsupported;
        const unsigned error = canDelete ? files.OpenForDelete(path,access,share&3,directory,handle) :
            files.Open(path,access,share&3,3,0,handle,detail);
        unsigned status = 0;
        switch (error) {
        case 0: break;
        case 2: status = 0xc0000034; break;
        case 3: status = 0xc000003a; break;
        case 5: status = 0xc0000022; break;
        case 19: status = 0xc00000a2; break;
        case 32: status = 0xc0000043; break;
        case 123: status = badName; break;
        default: status = unsupported; break;
        }
        const unsigned io[2] = {status,status ? 0u : 1u}; // FILE_OPENED
        if (!write(a[3],io,sizeof io) || (!status && !write(a[0],&handle,4))) {
            if (!status) files.Close(handle);
            return BadAddress;
        }
        return status;
    }
    API_CASE("NtSetInformationFile") {
        // XP probes DELETE rights before recycling. The first disposition
        // marks the object and the second cancels it, both on the same
        // handle. An uncanceled disposition takes effect at final close.
        if (!a[1] || !virtual_memory.Access(a[1],8,true)) return BadAddress;
        unsigned status = 0;
        unsigned char remove = 0;
        if (a[4]!=13) status = 0xc0000003; // FileDispositionInformation
        else if (!a[3]) status = 0xc0000004;
        else if (!read(a[2],&remove,1)) return BadAddress;
        else switch (files.SetDisposition(a[0],remove!=0)) {
        case 0: break;
        case 6: status = 0xc0000008; break;
        case 8: status = 0xc0000017; break;
        case 19: status = 0xc00000a2; break;
        case 32: status = 0xc0000043; break;
        case 145: status = 0xc0000101; break; // STATUS_DIRECTORY_NOT_EMPTY
        default: status = 0xc0000022; break;
        }
        const unsigned io[2] = {status,0};
        return write(a[1],io,sizeof io) ? status : BadAddress;
    }
    API_CASE("NtQueryInformationFile")
    API_CASE("NtFsControlFile") {
        const bool control = API_IS(name,"NtFsControlFile");
        const unsigned iosb = a[control ? 4 : 1];
        if (!iosb || !virtual_memory.Access(iosb,8,true)) return BadAddress;
        const Files::Node *node = nullptr;
        if (files.Information(a[0],node) || !node) return 0xc0000008;
        unsigned status = 0, size = 0, out[10]{};
        if (control) {
            // No NTFS reparse points or alternate streams on guest volumes.
            status = a[5] == 0x900a8 ? 0xc0000275 : 0xc0000010;
        } else {
            switch (a[4]) {
            case 5: // FileStandardInformation
                size = 24;
                out[0] = out[2] = node->size;
                out[4] = 1;
                out[5] = (node->attributes & 16) ? 0x100 : 0;
                break;
            case 6: // FileInternalInformation
                size = 8;
                out[0] = unsigned(node->identity);
                out[1] = unsigned(node->identity >> 32);
                break;
            case 35: // FileAttributeTagInformation
                size = 8;
                out[0] = node->attributes;
                break;
            default: status = 0xc0000003; break; // STATUS_INVALID_INFO_CLASS
            }
            if (size > a[3]) { status = 0xc0000004; size = 0; }
            if (size && !write(a[2],out,size)) return BadAddress;
        }
        const unsigned io[2] = {status,size};
        return write(iosb,io,sizeof io) ? status : BadAddress;
    }
